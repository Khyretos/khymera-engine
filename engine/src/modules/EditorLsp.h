#pragma once

// The Code tab's language servers (task 52): clangd for C++ and lua-language-server for Lua, spoken to
// over the Language Server Protocol (JSON-RPC on the server's stdin/stdout). Only what the tab uses:
// open/change/close a file, the problems the server sends back, completion and hover.
// A server that is not installed is simply not used: the built-in checker and word lists still work.
// The message framing is plain functions so tests/test_code_check.cpp can test it without a server.
// Credit: written from the protocol's specification, Microsoft's "Language Server Protocol Specification"
// (https://microsoft.github.io/language-server-protocol/, MIT); no client code taken.

#include "khy/Diagnostic.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy::lsp {

// "Content-Length: N\r\n\r\n<json>", what goes down the pipe.
std::string frame(const std::string& json);
// Takes every whole message out of `buffer` (the bytes read so far); a partial one stays for next time.
std::vector<std::string> unframe(std::string& buffer);
// A file's "file:///..." URI (absolute, forward slashes, unsafe bytes as %XX), as servers name files.
std::string fileUri(const std::string& path);
// The file path in a "file://" URI (%XX decoded).
std::string pathFromUri(const std::string& uri);
// A "textDocument/publishDiagnostics" message's params as the engine's Diagnostic (1-based, inclusive end).
std::vector<Diagnostic> diagnosticsFrom(const std::string& paramsJson, const std::string& source, std::string& path);
// The completion words in a "textDocument/completion" result (a list or {items: [...]}), best first.
std::vector<std::string> completionWords(const std::string& resultJson, size_t max);
// The text of a "textDocument/hover" result (plain text, Markdown marks left as they are).
std::string hoverText(const std::string& resultJson);
// The answer to a server's workspace/configuration request: for each asked item, its "section" looked up in
// `settingsJson` (an object of sections, {"Lua": {...}}), else null. lua-language-server asks for "Lua" this way.
std::string configurationResult(const std::string& settingsJson, const std::string& paramsJson);

// The folder in `dir` holding a compile_commands.json for clangd: `dir` itself, else its newest build*/
// folder (build/, build-release/, build-debug/ ...). "" when there is none.
std::string compileDatabaseDir(const std::string& dir);

// Where a program is: KHY_<ENV> if set, else the first match on PATH. "" when not found.
std::string findProgram(const char* name, const char* env);

// One language server, run as a child process and spoken to through its stdin/stdout.
class Client {
public:
    Client() = default;
    ~Client(); // stops the server
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // Starts `program args...` in `rootDir` and sends "initialize". False (and status() says why) when it can't.
    bool start(const std::string& name, const std::string& program, const std::vector<std::string>& args, const std::string& rootDir);
    // The settings the server asks for (workspace/configuration) and is sent once it is ready
    // (workspace/didChangeConfiguration): an object of sections as JSON. Set before start().
    void setSettings(const std::string& settingsJson) { m_settings = settingsJson; }
    // Asks the server to shut down and exit, then ends its process.
    void stop();
    bool running() const { return m_running; }                  // started and not stopped
    const std::string& name() const { return m_name; }          // the name start() was given ("clangd")
    const std::string& status() const { return m_status; }      // a line for the tab: running, not installed, why it failed

    // The tab opened a file (textDocument/didOpen, version 1) with this text.
    void open(const std::string& path, const std::string& languageId, const std::string& text);
    // The file's whole text now (textDocument/didChange, the next version).
    void change(const std::string& path, const std::string& text);
    // The tab closed the file (textDocument/didClose); its problems are forgotten.
    void close(const std::string& path);
    // 0-based line and column (bytes; clangd and lua-language-server both take UTF-8 offsets when asked).
    void requestCompletion(const std::string& path, int line, int col);
    // Asks what is under (line, col); the answer comes as hover() with a new hoverSeq().
    void requestHover(const std::string& path, int line, int col);

    // Reads what the server sent; call once a frame.
    void poll();

    // The problems the server last sent for this file (empty when none).
    const std::vector<Diagnostic>& diagnostics(const std::string& path) const;
    // The last completion answer and hover answer, and a counter that goes up with each new one.
    const std::vector<std::string>& completions() const { return m_completions; }
    uint64_t completionSeq() const { return m_completionSeq; } // goes up with each completion answer
    const std::string& hover() const { return m_hover; }       // the last hover answer's text
    uint64_t hoverSeq() const { return m_hoverSeq; }           // goes up with each hover answer
    // Done loading: initialized, no work in progress ($/progress, such as LuaLS's "Workspace loading"), and its first
    // problems sent. A hover asked before this can come back empty.
    bool settled() const { return m_ready && m_progress.empty() && m_sawDiagnostics; }
    // What it is busy with now ("Workspace loading 3/40"), "" when nothing.
    const std::string& progress() const { return m_progressText; }

private:
    // Frames and writes one message to the server.
    void send(const std::string& json);
    // A JSON-RPC request with a new id (idOut); queued until "initialize" is answered.
    void request(const std::string& method, const std::string& paramsJson, int& idOut);
    // A JSON-RPC notification (no answer); queued until "initialize" is answered.
    void notify(const std::string& method, const std::string& paramsJson);
    // One message from the server: an answer, a notification (problems, progress) or a request it is answered.
    void handle(const std::string& message);

    std::string m_name, m_status;
    bool m_running = false, m_ready = false;
    std::vector<std::string> m_queued; // sent once "initialize" is answered
    std::string m_in;
    int m_nextId = 1, m_initId = 0, m_completionId = 0, m_hoverId = 0;
    std::map<std::string, int> m_versions;
    std::map<std::string, std::vector<Diagnostic>> m_diagnostics;
    std::vector<std::string> m_completions;
    uint64_t m_completionSeq = 0, m_hoverSeq = 0;
    std::string m_hover;
    std::string m_settings = "{}";
    std::map<std::string, std::string> m_progress; // $/progress tokens begun and not ended -> their title
    std::string m_progressText;
    bool m_sawDiagnostics = false;
#if defined(_WIN32)
    void* m_process = nullptr;
    void* m_toServer = nullptr;
    void* m_fromServer = nullptr;
#else
    [[maybe_unused]] int m_pid = -1; // not on the web: no language servers there
    [[maybe_unused]] int m_fd = -1;
#endif
};

} // namespace khy::lsp
