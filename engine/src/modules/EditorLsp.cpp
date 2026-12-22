// The Code tab's LSP client (EditorLsp.h).
#include "EditorLsp.h"
#include "khy/Log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
#define KHY_LSP_POSIX 1
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // macOS: SO_NOSIGPIPE on the socket instead
#endif
#endif

namespace khy::lsp {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
// JSON as text. A byte that isn't UTF-8 (an old file saved with one \xE9 in a comment) becomes the replacement character:
// dump() alone throws there, which switched the whole editor off with its unsaved work (R48).
std::string jsonText(const json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }
} // namespace

std::string frame(const std::string& body) { return "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body; }

std::vector<std::string> unframe(std::string& buffer) {
    std::vector<std::string> out;
    for (;;) {
        const size_t headerEnd = buffer.find("\r\n\r\n");
        if (headerEnd == std::string::npos) break;
        size_t length = 0;
        bool found = false;
        for (size_t at = 0; at < headerEnd;) {
            size_t eol = buffer.find("\r\n", at);
            if (eol == std::string::npos || eol > headerEnd) eol = headerEnd;
            const std::string line = buffer.substr(at, eol - at);
            static constexpr const char kLength[] = "content-length:";
            std::string lower = line.substr(0, sizeof kLength - 1);
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (lower == kLength) {
                length = size_t(std::strtoull(line.c_str() + sizeof kLength - 1, nullptr, 10));
                found = true;
            }
            at = eol + 2;
        }
        if (!found) { // not a header we understand: drop it
            buffer.erase(0, headerEnd + 4);
            continue;
        }
        if (buffer.size() < headerEnd + 4 + length) break;
        out.push_back(buffer.substr(headerEnd + 4, length));
        buffer.erase(0, headerEnd + 4 + length);
    }
    return out;
}

std::string fileUri(const std::string& path) {
    std::error_code ec;
    std::string p = fs::absolute(path, ec).generic_string();
    if (ec) p = fs::path(path).generic_string();
    std::string out = "file://";
    if (!p.empty() && p[0] != '/') out += '/'; // C:/x -> file:///C:/x
    static constexpr const char kHex[] = "0123456789ABCDEF";
    for (char ch : p) {
        const auto c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) || std::strchr("/-._~:", c)) out += char(c);
        else {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 15];
        }
    }
    return out;
}

std::string pathFromUri(const std::string& uri) {
    std::string p = uri.rfind("file://", 0) == 0 ? uri.substr(7) : uri;
    std::string out;
    for (size_t i = 0; i < p.size(); ++i) {
        if (p[i] == '%' && i + 2 < p.size()) {
            out += char(std::strtol(p.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            out += p[i];
        }
    }
    if (out.size() > 2 && out[0] == '/' && out[2] == ':') out.erase(0, 1); // /C:/x -> C:/x
    return out;
}

std::vector<Diagnostic> diagnosticsFrom(const std::string& paramsJson, const std::string& source, std::string& path) {
    std::vector<Diagnostic> out;
    const json p = json::parse(paramsJson, nullptr, false);
    if (!p.is_object()) return out;
    path = pathFromUri(p.value("uri", std::string()));
    if (!p.contains("diagnostics") || !p["diagnostics"].is_array()) return out;
    for (const json& d : p["diagnostics"]) {
        Diagnostic x;
        x.source = d.contains("source") && d["source"].is_string() ? d["source"].get<std::string>() : source;
        x.file = path;
        const json r = d.value("range", json::object());
        const json s = r.value("start", json::object()), e = r.value("end", json::object());
        x.range.line = s.value("line", 0) + 1;
        x.range.col = s.value("character", 0) + 1;
        x.range.endLine = e.value("line", 0) + 1;
        x.range.endCol = std::max(e.value("character", 0), 1); // LSP's end is exclusive, ours inclusive
        if (x.range.endLine < x.range.line || (x.range.endLine == x.range.line && x.range.endCol < x.range.col)) {
            x.range.endLine = x.range.line;
            x.range.endCol = x.range.col;
        }
        switch (d.value("severity", 1)) {
        case 1: x.severity = Severity::Error; break;
        case 2: x.severity = Severity::Warning; break;
        case 3: x.severity = Severity::Info; break;
        default: x.severity = Severity::Hint; break;
        }
        if (d.contains("code")) x.code = d["code"].is_string() ? d["code"].get<std::string>() : jsonText(d["code"]);
        x.message = d.value("message", std::string());
        if (const size_t nl = x.message.find('\n'); nl != std::string::npos) x.message.resize(nl);
        out.push_back(std::move(x));
    }
    return out;
}

std::vector<std::string> completionWords(const std::string& resultJson, size_t max) {
    std::vector<std::string> out;
    const json r = json::parse(resultJson, nullptr, false);
    const json* items = &r;
    if (r.is_object() && r.contains("items")) items = &r["items"];
    if (!items->is_array()) return out;
    std::vector<std::pair<std::string, std::string>> sorted; // sortText, word
    for (const json& it : *items) {
        if (!it.is_object()) continue;
        std::string word = it.value("insertText", std::string());
        if (it.contains("textEdit") && it["textEdit"].is_object()) word = it["textEdit"].value("newText", word);
        if (word.empty()) word = it.value("label", std::string());
        // Snippets ("play(${1:clip})") and clangd's leading space or bullet: keep the name only.
        while (!word.empty() && (word[0] == ' ' || static_cast<unsigned char>(word[0]) >= 0x80)) word.erase(0, 1);
        const size_t cut = word.find_first_of("($ \t<");
        if (cut != std::string::npos) word.resize(cut);
        if (word.empty()) continue;
        sorted.push_back({ it.value("sortText", word), word });
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [key, word] : sorted) {
        if (std::find(out.begin(), out.end(), word) != out.end()) continue;
        out.push_back(word);
        if (out.size() >= max) break;
    }
    return out;
}

std::string hoverText(const std::string& resultJson) {
    const json r = json::parse(resultJson, nullptr, false);
    if (!r.is_object() || !r.contains("contents")) return {};
    const json& c = r["contents"];
    auto one = [](const json& x) -> std::string {
        if (x.is_string()) return x.get<std::string>();
        if (x.is_object()) return x.value("value", std::string());
        return {};
    };
    std::string out;
    if (c.is_array())
        for (const json& x : c) out += (out.empty() ? "" : "\n") + one(x);
    else
        out = one(c);
    // Drop Markdown fences: the tooltip shows plain text.
    for (size_t at; (at = out.find("```")) != std::string::npos;) {
        size_t end = out.find('\n', at);
        out.erase(at, (end == std::string::npos ? out.size() : end + 1) - at);
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}

std::string findProgram(const char* name, const char* env) {
    if (const char* e = std::getenv(env); e && *e) return e;
    const char* path = std::getenv("PATH");
    if (!path) return {};
#if defined(_WIN32)
    const char sep = ';';
    const std::string exe = std::string(name) + ".exe";
#else
    const char sep = ':';
    const std::string exe = name;
#endif
    std::string list = path;
    for (size_t at = 0; at <= list.size();) {
        size_t end = list.find(sep, at);
        if (end == std::string::npos) end = list.size();
        const fs::path candidate = fs::path(list.substr(at, end - at)) / exe;
        std::error_code ec;
        if (end > at && fs::is_regular_file(candidate, ec)) return candidate.string();
        at = end + 1;
    }
    return {};
}

// ---------------------------------------------------------------- the client

Client::~Client() { stop(); }

bool Client::start(const std::string& name, const std::string& program, const std::vector<std::string>& args, const std::string& rootDir) {
    stop();
    m_name = name;
    if (program.empty()) {
        m_status = name + " is not installed (put it on PATH to get its errors and completion)";
        return false;
    }
#if defined(KHY_LSP_POSIX)
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) {
        m_status = "can't start " + name + ": no socket";
        return false;
    }
    const pid_t pid = fork();
    if (pid < 0) {
        ::close(fds[0]);
        ::close(fds[1]);
        m_status = "can't start " + name;
        return false;
    }
    if (pid == 0) {
        dup2(fds[1], 0);
        dup2(fds[1], 1);
        const int null = ::open("/dev/null", O_WRONLY);
        if (null >= 0) dup2(null, 2);
        ::close(fds[0]);
        if (!rootDir.empty() && chdir(rootDir.c_str()) != 0) _exit(126);
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(program.c_str()));
        for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execvp(program.c_str(), argv.data());
        _exit(127);
    }
    ::close(fds[1]);
#if defined(SO_NOSIGPIPE)
    const int one = 1;
    setsockopt(fds[0], SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    m_pid = pid;
    m_fd = fds[0];
#elif defined(_WIN32)
    SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, TRUE };
    HANDLE inRead = nullptr, inWrite = nullptr, outRead = nullptr, outWrite = nullptr;
    if (!CreatePipe(&inRead, &inWrite, &sa, 0) || !CreatePipe(&outRead, &outWrite, &sa, 0)) {
        m_status = "can't start " + name + ": no pipe";
        return false;
    }
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = inRead;
    si.hStdOutput = outWrite;
    si.hStdError = nullptr;
    std::string cmd = "\"" + program + "\"";
    for (const std::string& a : args) cmd += " \"" + a + "\"";
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, rootDir.empty() ? nullptr : rootDir.c_str(), &si, &pi);
    CloseHandle(inRead);
    CloseHandle(outWrite);
    if (!ok) {
        CloseHandle(inWrite);
        CloseHandle(outRead);
        m_status = "can't start " + program;
        return false;
    }
    CloseHandle(pi.hThread);
    m_process = pi.hProcess;
    m_toServer = inWrite;
    m_fromServer = outRead;
#else
    (void)args;
    (void)rootDir;
    m_status = name + ": language servers run on desktop only";
    return false;
#endif
    m_running = true;
    m_ready = false;
    m_progress.clear();
    m_progressText.clear();
    m_sawDiagnostics = false;
    m_status = name + " starting";
    json params = { { "processId", nullptr },
                    { "rootUri", rootDir.empty() ? json(nullptr) : json(fileUri(rootDir)) },
                    { "capabilities",
                      { { "general", { { "positionEncodings", { "utf-8" } } } },
                        // Without these lua-language-server never asks for the settings (workspace/configuration),
                        // so the engine's API library was not loaded and physics, Vec ... read as undefined globals.
                        { "workspace", { { "configuration", true }, { "didChangeConfiguration", { { "dynamicRegistration", false } } } } },
                        // Progress reports ($/progress): the editor knows when LuaLS has loaded the workspace (settled()).
                        { "window", { { "workDoneProgress", true } } },
                        { "textDocument",
                          { { "publishDiagnostics", json::object() },
                            { "completion", { { "completionItem", { { "snippetSupport", false } } } } },
                            { "hover", { { "contentFormat", { "plaintext", "markdown" } } } } } } } },
                    { "initializationOptions", json::object() } };
    request("initialize", jsonText(params), m_initId);
    return true;
}

// The PC builds in build-release: looking in build/ alone missed it, and clangd ran without a database (21 false
// errors on ScriptVM.cpp opened from the docs).
std::string compileDatabaseDir(const std::string& dirText) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir(dirText);
    if (fs::exists(dir / "compile_commands.json", ec)) return dir.string();
    std::string best;
    fs::file_time_type newest{};
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (e.path().filename().string().rfind("build", 0) != 0 || !e.is_directory(ec)) continue;
        const fs::path db = e.path() / "compile_commands.json";
        if (!fs::exists(db, ec)) continue;
        const auto t = fs::last_write_time(db, ec);
        if (best.empty() || t > newest) {
            best = e.path().string();
            newest = t;
        }
    }
    return best;
}

std::string configurationResult(const std::string& settingsJson, const std::string& paramsJson) {
    const json settings = json::parse(settingsJson, nullptr, false);
    const json params = json::parse(paramsJson, nullptr, false);
    json out = json::array();
    if (params.is_object() && params.contains("items") && params["items"].is_array())
        for (const json& item : params["items"]) {
            const std::string section = item.is_object() ? item.value("section", std::string()) : std::string();
            out.push_back(settings.is_object() && !section.empty() && settings.contains(section) ? settings[section] : json(nullptr));
        }
    return jsonText(out);
}

void Client::stop() {
    if (!m_running) return;
    m_ready = true; // send straight away, not queued
    int id = 0;
    request("shutdown", "null", id);
    notify("exit", "null");
#if defined(KHY_LSP_POSIX)
    ::close(m_fd);
    m_fd = -1;
    // Give it a moment to leave by itself, then make sure.
    for (int i = 0; i < 20; ++i) {
        if (waitpid(m_pid, nullptr, WNOHANG) == m_pid) {
            m_pid = -1;
            break;
        }
        usleep(5000);
    }
    if (m_pid > 0) {
        kill(m_pid, SIGKILL);
        waitpid(m_pid, nullptr, 0);
        m_pid = -1;
    }
#elif defined(_WIN32)
    CloseHandle(m_toServer);
    CloseHandle(m_fromServer);
    if (WaitForSingleObject(m_process, 100) != WAIT_OBJECT_0) TerminateProcess(m_process, 0);
    CloseHandle(m_process);
    m_process = m_toServer = m_fromServer = nullptr;
#endif
    m_running = false;
    m_versions.clear();
    m_diagnostics.clear();
    m_queued.clear();
    m_in.clear();
    m_status = m_name + " stopped";
}

void Client::send(const std::string& body) {
    if (!m_running) return;
    const std::string data = frame(body);
#if defined(KHY_LSP_POSIX)
    size_t done = 0;
    for (int spins = 0; done < data.size() && spins < 2000;) {
        const ssize_t n = ::send(m_fd, data.data() + done, data.size() - done, MSG_NOSIGNAL);
        if (n > 0) done += size_t(n);
        else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            ++spins;
            usleep(200);
        } else {
            m_status = m_name + " stopped answering";
            m_running = false;
            return;
        }
    }
#elif defined(_WIN32)
    DWORD written = 0;
    if (!WriteFile(m_toServer, data.data(), DWORD(data.size()), &written, nullptr)) {
        m_status = m_name + " stopped answering";
        m_running = false;
    }
#endif
}

void Client::request(const std::string& method, const std::string& paramsJson, int& idOut) {
    idOut = m_nextId++;
    const std::string body = R"({"jsonrpc":"2.0","id":)" + std::to_string(idOut) + R"(,"method":")" + method + R"(","params":)" + paramsJson + "}";
    if (!m_ready && method != "initialize") m_queued.push_back(body);
    else send(body);
}

void Client::notify(const std::string& method, const std::string& paramsJson) {
    const std::string body = R"({"jsonrpc":"2.0","method":")" + method + R"(","params":)" + paramsJson + "}";
    if (!m_ready) m_queued.push_back(body);
    else send(body);
}

void Client::open(const std::string& path, const std::string& languageId, const std::string& text) {
    if (!m_running) return;
    m_versions[path] = 1;
    notify("textDocument/didOpen", jsonText(json{ { "textDocument", { { "uri", fileUri(path) }, { "languageId", languageId }, { "version", 1 }, { "text", text } } } }));
}

void Client::change(const std::string& path, const std::string& text) {
    if (!m_running) return;
    const int v = ++m_versions[path];
    notify("textDocument/didChange",
           jsonText(json{ { "textDocument", { { "uri", fileUri(path) }, { "version", v } } }, { "contentChanges", json::array({ { { "text", text } } }) } }));
}

void Client::close(const std::string& path) {
    if (!m_running) return;
    m_versions.erase(path);
    m_diagnostics.erase(path);
    notify("textDocument/didClose", jsonText(json{ { "textDocument", { { "uri", fileUri(path) } } } }));
}

void Client::requestCompletion(const std::string& path, int line, int col) {
    if (!m_running) return;
    request("textDocument/completion", jsonText(json{ { "textDocument", { { "uri", fileUri(path) } } }, { "position", { { "line", line }, { "character", col } } } }),
            m_completionId);
}

void Client::requestHover(const std::string& path, int line, int col) {
    if (!m_running) return;
    request("textDocument/hover", jsonText(json{ { "textDocument", { { "uri", fileUri(path) } } }, { "position", { { "line", line }, { "character", col } } } }), m_hoverId);
}

void Client::poll() {
    if (!m_running) return;
#if defined(KHY_LSP_POSIX) || defined(_WIN32)
    char buf[16384];
#endif
#if defined(KHY_LSP_POSIX)
    for (;;) {
        const ssize_t n = recv(m_fd, buf, sizeof buf, MSG_DONTWAIT);
        if (n > 0) {
            m_in.append(buf, size_t(n));
            continue;
        }
        if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
            m_status = m_name + " exited";
            m_running = false;
        }
        break;
    }
#elif defined(_WIN32)
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(m_fromServer, nullptr, 0, nullptr, &avail, nullptr)) {
            m_status = m_name + " exited";
            m_running = false;
            break;
        }
        if (avail == 0) break;
        DWORD got = 0;
        if (!ReadFile(m_fromServer, buf, std::min<DWORD>(avail, sizeof buf), &got, nullptr) || got == 0) break;
        m_in.append(buf, got);
    }
#endif
    for (const std::string& m : unframe(m_in)) {
        try {
            handle(m);
        } catch (const json::exception& e) { // an answer with a field of another type than the protocol's: skipped
            log::get("Editor")->warn("Code: {} sent an answer the editor can't read ({})", m_name, e.what());
        }
    }
}

void Client::handle(const std::string& message) {
    const json m = json::parse(message, nullptr, false);
    if (!m.is_object()) return;
    if (m.contains("method") && m.contains("id")) {
        // A request from the server (workspace/configuration, window/workDoneProgress/create ...): answer with nothing.
        json reply = { { "jsonrpc", "2.0" }, { "id", m["id"] }, { "result", nullptr } };
        if (m["method"] == "workspace/configuration" && m.contains("params"))
            reply["result"] = json::parse(configurationResult(m_settings, jsonText(m["params"])), nullptr, false);
        send(jsonText(reply));
        return;
    }
    if (m.contains("method")) {
        if (m["method"] == "$/progress" && m.contains("params") && m["params"].is_object()) {
            const json& p = m["params"];
            const std::string token = p.contains("token") ? jsonText(p["token"]) : std::string();
            const json v = p.value("value", json::object());
            const std::string kind = v.is_object() ? v.value("kind", std::string()) : std::string();
            // clangd's background index of the whole project ("indexing", minutes) is not loading this file: not waited for.
            if (kind == "begin" && token.find("backgroundIndexProgress") != std::string::npos) return;
            if (kind == "begin") m_progress[token] = v.value("title", std::string());
            else if (kind == "end") m_progress.erase(token);
            m_progressText.clear();
            if (kind != "end" && m_progress.count(token)) {
                m_progressText = m_progress[token];
                if (v.is_object() && v.contains("message") && v["message"].is_string()) m_progressText += " " + v["message"].get<std::string>();
            } else if (!m_progress.empty()) {
                m_progressText = m_progress.begin()->second;
            }
            return;
        }
        if (m["method"] == "textDocument/publishDiagnostics" && m.contains("params")) {
            m_sawDiagnostics = true;
            std::string path;
            auto list = diagnosticsFrom(jsonText(m["params"]), m_name, path);
            // Store under the path as the editor opened it.
            for (const auto& [open, v] : m_versions)
                if (fileUri(open) == m["params"].value("uri", std::string())) path = open;
            m_diagnostics[path] = std::move(list);
        }
        return;
    }
    if (!m.contains("id") || !m["id"].is_number_integer()) return;
    const int id = m["id"].get<int>();
    if (id == m_initId && !m_ready) { // initialize answered
        m_ready = true;
        m_status = m_name + " running";
        send(R"({"jsonrpc":"2.0","method":"initialized","params":{}})");
        if (m_settings != "{}") // the settings pushed too: some servers read them only this way
            send(jsonText(json{ { "jsonrpc", "2.0" }, { "method", "workspace/didChangeConfiguration" },
                       { "params", { { "settings", json::parse(m_settings, nullptr, false) } } } }));
        for (const std::string& q : m_queued) send(q);
        m_queued.clear();
        return;
    }
    const std::string result = m.contains("result") ? jsonText(m["result"]) : "null";
    if (id == m_completionId) {
        m_completions = completionWords(result, 12);
        ++m_completionSeq;
    } else if (id == m_hoverId) {
        m_hover = hoverText(result);
        ++m_hoverSeq;
    }
}

const std::vector<Diagnostic>& Client::diagnostics(const std::string& path) const {
    static const std::vector<Diagnostic> none;
    const auto it = m_diagnostics.find(path);
    return it == m_diagnostics.end() ? none : it->second;
}

} // namespace khy::lsp
