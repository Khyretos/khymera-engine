#include "khy/server/RunVerifier.h"

#include "khy/Concat.h"
#include "khy/DataFile.h"
#include "../backends/sdl/TestHarness.h"
#include "khy/server/ServerFiles.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <mutex>
#include <set>
#include <system_error>
#include <thread>

#if !defined(_WIN32)
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace khy::server {

const VerifiedBoard* VerifySettings::find(const std::string& board) const {
    for (const VerifiedBoard& b : boards)
        if (b.board == board) return &b;
    return nullptr;
}

std::optional<VerdictSummary> parseVerdict(const std::string& json, std::string* error) {
    auto fail = [&](const std::string& why) -> std::optional<VerdictSummary> {
        if (error) *error = why;
        return std::nullopt;
    };
    const nlohmann::json j = khy::datafile::parseJsonSafe(json);
    if (j.is_discarded() || !j.is_object()) return fail("the verdict isn't JSON");
    if (!j.contains("verified") || !j["verified"].is_boolean()) return fail("the verdict says nothing about \"verified\"");
    VerdictSummary v;
    v.verified = j["verified"].get<bool>();
    if (j.contains("claims") && j["claims"].is_array())
        for (const nlohmann::json& c : j["claims"]) {
            if (!c.is_object() || !c.contains("key") || !c["key"].is_string() || !c.contains("value") || !c["value"].is_string()) continue;
            VerdictClaim vc;
            vc.key = c["key"].get<std::string>();
            vc.value = c["value"].get<std::string>();
            vc.frame = c.contains("frame") && c["frame"].is_number_unsigned() ? c["frame"].get<uint64_t>() : 0;
            vc.confirmed = c.contains("confirmed") && c["confirmed"].is_boolean() && c["confirmed"].get<bool>();
            v.claims.push_back(std::move(vc));
        }
    if (j.contains("problems") && j["problems"].is_array())
        for (const nlohmann::json& p : j["problems"])
            if (p.is_string()) v.problems.push_back(p.get<std::string>());
    return v;
}

std::optional<int32_t> scoreOnBoard(const VerifiedBoard& board, const std::vector<VerdictClaim>& claims, std::string& why) {
    std::optional<int32_t> best;
    bool sawScore = false;
    std::string mismatch;
    // The setup in force so far: the latest confirmed claim of each key.
    std::map<std::string, std::string> setup;
    for (const VerdictClaim& c : claims) {
        if (!c.confirmed) continue;
        if (c.key != board.score) {
            setup[c.key] = c.value;
            continue;
        }
        sawScore = true;
        bool fits = true;
        for (const auto& [key, want] : board.require) {
            const auto it = setup.find(key);
            if (it == setup.end() || it->second != want) {
                fits = false;
                mismatch = concat(key, " was ", (it == setup.end() ? std::string("never claimed") : concat("'", it->second, "'")), ", the board needs '", want, "'");
                break;
            }
        }
        if (!fits) continue;
        char* end = nullptr;
        const double v = std::strtod(c.value.c_str(), &end);
        if (end == c.value.c_str() || *end != '\0' || !std::isfinite(v)) {
            mismatch = board.score + " = '" + c.value + "' isn't a number";
            continue;
        }
        const double scaled = std::round(v * board.scale);
        if (scaled < -2147483648.0 || scaled > 2147483647.0) {
            mismatch = board.score + " = " + c.value + " is out of range";
            continue;
        }
        const int32_t s = static_cast<int32_t>(scaled);
        if (!best || (board.lowerIsBetter ? s < *best : s > *best)) best = s;
    }
    if (best) return best;
    why = !sawScore ? "the run never claimed " + board.score : mismatch;
    return std::nullopt;
}

// ---- the queue

struct RunVerifier::State {
    struct Job {
        uint32_t id;
        int player;
        std::string playerName, board, replayPath;
    };
    VerifySettings settings;
    std::string runsDir;
    mutable std::mutex lock;
    std::condition_variable wake;
    std::deque<Job> waiting;
    std::vector<Result> done;
    std::set<long> children; // pids running now
    size_t running = 0;
    uint32_t nextId = 1;
    bool stopping = false;
    std::vector<std::thread> workers;

    Result verify(const Job& job);
    void work();
};

namespace {

std::string stamp() {
    // Run files are named by time, so they sort in the order they came in.
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

} // namespace

RunVerifier::Result RunVerifier::State::verify(const Job& job) {
    Result r;
    r.id = job.id;
    r.player = job.player;
    r.playerName = job.playerName;
    r.board = job.board;
    r.replayPath = job.replayPath;
    const VerifiedBoard* board = settings.find(job.board);
    const std::string verdictPath = job.replayPath + ".verdict.json";
    const std::string logPath = job.replayPath + ".log";
    const auto start = std::chrono::steady_clock::now(); // determinism: ok (how long a verify took, for the log)
    auto finish = [&](Outcome o, const std::string& reason) {
        r.outcome = o;
        r.reason = reason;
        r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); // determinism: ok (log)
        return r;
    };
    if (!board) return finish(Outcome::Rejected, "no such board");
    if (settings.command.empty()) return finish(Outcome::Rejected, "this server has no game to verify runs with (verify.command)");
#if defined(_WIN32)
    return finish(Outcome::Rejected, "verifying runs needs a Linux or macOS server for now");
#else
    std::vector<std::string> envText;
    for (char** e = environ; e && *e; ++e) {
        const std::string kv = *e;
        const std::string key = kv.substr(0, kv.find('='));
        if (key == "KHY_REPLAY" || key == "KHY_REPLAY_VERIFY" || key == "KHY_REPLAY_SAVE" || settings.env.count(key)) continue;
        envText.push_back(kv);
    }
    for (const auto& [k, v] : settings.env) envText.push_back(concat(k, "=", v));
    envText.push_back("KHY_REPLAY=" + job.replayPath);
    envText.push_back("KHY_REPLAY_VERIFY=" + verdictPath);
    std::vector<char*> envp, argv;
    for (std::string& s : envText) envp.push_back(s.data());
    envp.push_back(nullptr);
    std::vector<std::string> args = settings.command;
    for (std::string& s : args) argv.push_back(s.data());
    argv.push_back(nullptr);

    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&files, STDOUT_FILENO, logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&files, STDOUT_FILENO, STDERR_FILENO);
    pid_t pid = 0;
    const int spawned = posix_spawnp(&pid, argv[0], &files, nullptr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&files);
    if (spawned != 0) return finish(Outcome::Rejected, "couldn't start the game to verify with (" + settings.command[0] + ")");
    {
        std::lock_guard<std::mutex> g(lock);
        children.insert(pid);
    }
    int status = 0;
    bool timedOut = false;
    const auto deadline = start + std::chrono::seconds(settings.timeoutSeconds);
    for (;;) {
        const pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid || w < 0) break;
        bool stop = false;
        {
            std::lock_guard<std::mutex> g(lock);
            stop = stopping;
        }
        if (stop || std::chrono::steady_clock::now() > deadline) { // determinism: ok (a server's timeout)
            timedOut = !stop;
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    {
        std::lock_guard<std::mutex> g(lock);
        children.erase(pid);
    }
    if (timedOut) return finish(Outcome::Rejected, "the verify took longer than " + std::to_string(settings.timeoutSeconds) + " s");
    std::string text;
    if (!readFile(verdictPath, text)) {
        const std::string how = WIFEXITED(status) ? "exited with " + std::to_string(WEXITSTATUS(status))
                                                  : WIFSIGNALED(status) ? "died (signal " + std::to_string(WTERMSIG(status)) + ")" : "stopped";
        return finish(Outcome::Rejected, "the game " + how + " without a verdict (see " + logPath + ")");
    }
    std::string error;
    const std::optional<VerdictSummary> v = parseVerdict(text, &error);
    if (!v) return finish(Outcome::Rejected, error);
    if (!v->verified) return finish(Outcome::Rejected, v->problems.empty() ? std::string("not verified") : v->problems.front());
    std::string why;
    const std::optional<int32_t> score = scoreOnBoard(*board, v->claims, why);
    if (!score) return finish(Outcome::Rejected, "verified, but not a run for this board: " + why);
    r.score = *score;
    return finish(Outcome::Verified, {});
#endif
}

void RunVerifier::State::work() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> g(lock);
            wake.wait(g, [&] { return stopping || !waiting.empty(); });
            if (stopping) return;
            job = std::move(waiting.front());
            waiting.pop_front();
            ++running;
        }
        Result r = verify(job);
        if (r.outcome == Outcome::Verified && !settings.keepRuns) {
            std::error_code ec;
            std::filesystem::remove(job.replayPath, ec);
            std::filesystem::remove(job.replayPath + ".verdict.json", ec);
            std::filesystem::remove(job.replayPath + ".log", ec);
            r.replayPath.clear();
        }
        std::lock_guard<std::mutex> g(lock);
        --running;
        done.push_back(std::move(r));
    }
}

RunVerifier::RunVerifier(VerifySettings settings, std::string runsDir) : m(std::make_unique<State>()) {
    m->settings = std::move(settings);
    m->runsDir = std::move(runsDir);
    std::error_code ec;
    std::filesystem::create_directories(m->runsDir, ec);
    const unsigned jobs = std::max<unsigned>(1, m->settings.jobs);
    for (unsigned i = 0; i < jobs; ++i) m->workers.emplace_back([s = m.get()] { s->work(); });
}

RunVerifier::~RunVerifier() {
    {
        std::lock_guard<std::mutex> g(m->lock);
        m->stopping = true;
    }
    m->wake.notify_all();
    for (std::thread& t : m->workers) t.join();
}

uint32_t RunVerifier::submit(int player, const std::string& playerName, const std::string& board, const std::string& replayText, std::string& why) {
    const VerifiedBoard* b = m->settings.find(board);
    if (!b) {
        why = "this server doesn't verify runs for '" + board + "'";
        return 0;
    }
    if (replayText.size() > static_cast<size_t>(m->settings.maxReplayKB) * 1024) {
        why = "the run is bigger than this server takes (" + std::to_string(m->settings.maxReplayKB) + " KB)";
        return 0;
    }
    // Cheap checks before a whole game starts for it.
    Replay replay;
    std::string error;
    if (!replay.parse(replayText, &error)) {
        why = error.rfind("not a replay", 0) == 0 ? error : "not a replay: " + error;
        return 0;
    }
    const bool claimsScore = std::any_of(replay.claims.begin(), replay.claims.end(), [&](const Replay::Claim& c) { return c.key == b->score; });
    if (!claimsScore) {
        why = "the run never claims " + b->score + " (did it finish?)";
        return 0;
    }
    State::Job job;
    {
        std::lock_guard<std::mutex> g(m->lock);
        if (m->waiting.size() >= m->settings.queue) {
            why = "too many runs are waiting to be verified; try again in a while";
            return 0;
        }
        job.id = m->nextId++;
    }
    job.player = player;
    job.playerName = playerName;
    job.board = board;
    job.replayPath = (std::filesystem::path(m->runsDir) / (stamp() + "-" + std::to_string(job.id) + "-" + board + ".khyreplay")).string();
    if (!writeFileAtomic(job.replayPath, replayText, &error)) {
        why = "the server couldn't keep the run: " + error;
        return 0;
    }
    const uint32_t id = job.id;
    {
        std::lock_guard<std::mutex> g(m->lock);
        m->waiting.push_back(std::move(job));
    }
    m->wake.notify_one();
    return id;
}

std::vector<RunVerifier::Result> RunVerifier::poll() {
    std::lock_guard<std::mutex> g(m->lock);
    std::vector<Result> out;
    out.swap(m->done);
    return out;
}

size_t RunVerifier::waiting() const {
    std::lock_guard<std::mutex> g(m->lock);
    return m->waiting.size();
}

size_t RunVerifier::running() const {
    std::lock_guard<std::mutex> g(m->lock);
    return m->running;
}

const VerifySettings& RunVerifier::settings() const { return m->settings; }

} // namespace khy::server
