#include "khy/Parse.h"
#include "khy/GitRepo.h"

#include "khy/Isolation.h"
#include "khy/Platform.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>
#include <thread>

namespace khy::git {

namespace fs = std::filesystem;

Run run(const fs::path& folder, const std::vector<std::string>& args) {
    platform::ProcessSpec spec;
    // The project's own .git/config may come from someone else, and it can name programs that a plain look then starts
    // (CVE-2025-41390 in another program): the file watcher on `status`, hooks, the signature check on `log`. Off for every call.
    spec.args = { "git", "-C", folder.string(), "-c", "core.fsmonitor=false", "-c", "core.hooksPath=/dev/null", "-c", "log.showSignature=false" };
    spec.args.insert(spec.args.end(), args.begin(), args.end());
    spec.captureOutput = true;
    // Never a pager, a credential window or an editor: the panel waits for an answer, nobody types into git here.
    spec.setEnvironment = { { "GIT_TERMINAL_PROMPT", "0" }, { "GIT_PAGER", "cat" }, { "GIT_EDITOR", "true" }, { "LC_ALL", "C" } };
    Run r;
    std::string error;
    auto p = platform::Process::start(spec, &error);
    if (!p) {
        r.out = error.empty() ? "git could not be started" : error;
        return r;
    }
    char buf[8192];
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(60); // determinism: ok (a time limit on the git program)
    int code = -1;
    for (;;) {
        for (size_t n; (n = p->readOutput(buf, sizeof buf)) > 0;) r.out.append(buf, n);
        if (p->finished(&code)) break;
        if (std::chrono::steady_clock::now() > until) { // determinism: ok (a time limit on the git program)
            p->stop();
            r.out += "\ngit took longer than a minute and was stopped";
            return r;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    for (size_t n; (n = p->readOutput(buf, sizeof buf)) > 0;) r.out.append(buf, n);
    r.code = code;
    return r;
}

bool available() {
    static const bool there = run(fs::current_path(), { "--version" }).code == 0;
    return there;
}

bool hasRepo(const fs::path& folder) {
    std::error_code ec;
    fs::path at = fs::absolute(folder, ec);
    if (ec) return false;
    for (;; at = at.parent_path()) {
        if (fs::exists(at / ".git", ec)) return true;
        if (!at.has_relative_path() || at == at.parent_path()) return false;
    }
}

bool isRepo(const fs::path& folder) {
    const Run r = run(folder, { "rev-parse", "--is-inside-work-tree" });
    return r.code == 0 && r.out.rfind("true", 0) == 0;
}

namespace {

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
    }
    return out;
}

std::string firstLine(const std::string& text) {
    const std::vector<std::string> l = lines(text);
    for (const std::string& s : l)
        if (!s.empty()) return s;
    return {};
}

void fail(std::string* why, const Run& r, const char* doing) {
    if (!why) return;
    std::string said = r.out;
    while (!said.empty() && (said.back() == '\n' || said.back() == ' ')) said.pop_back();
    *why = std::string(doing) + (said.empty() ? std::string() : ": " + said);
}

// "path" or "old -> new" (renames) from a porcelain line's file part; quotes around odd names come off.
std::string porcelainPath(std::string part) {
    if (const size_t arrow = part.find(" -> "); arrow != std::string::npos) part = part.substr(arrow + 4);
    if (part.size() >= 2 && part.front() == '"' && part.back() == '"') part = part.substr(1, part.size() - 2);
    return part;
}

} // namespace

std::string prefixOf(const fs::path& folder) {
    std::string p = run(folder, { "rev-parse", "--show-prefix" }).out;
    while (!p.empty() && (p.back() == '\n' || p.back() == '\r')) p.pop_back();
    return p;
}

void parseStatus(const std::string& out, State& state, const std::string& prefix) {
    for (const std::string& line : lines(out)) {
        if (line.rfind("## ", 0) == 0) {
            std::string b = line.substr(3);
            if (b.rfind("No commits yet on ", 0) == 0) b = b.substr(18);
            if (b.rfind("HEAD (no branch)", 0) == 0) b.clear();
            const size_t bracket = b.find(" [");
            const std::string counts = bracket == std::string::npos ? std::string() : b.substr(bracket + 2);
            if (bracket != std::string::npos) b = b.substr(0, bracket);
            if (const size_t dots = b.find("..."); dots != std::string::npos) b = b.substr(0, dots);
            state.branch = b;
            auto number = [&](const char* word) {
                const size_t at = counts.find(word);
                return at == std::string::npos ? 0 : khy::toInt(counts.c_str() + at + std::char_traits<char>::length(word));
            };
            state.ahead = number("ahead ");
            state.behind = number("behind ");
            continue;
        }
        if (line.size() < 4) continue;
        Change c;
        const char x = line[0], y = line[1];
        c.path = porcelainPath(line.substr(3));
        // Porcelain paths are from the repository's top: the folder's own part, relative to it.
        if (!prefix.empty()) {
            if (c.path.rfind(prefix, 0) != 0) continue;
            c.path = c.path.substr(prefix.size());
        }
        if (x == '?' && y == '?') c.kind = '?';
        else if (x == 'U' || y == 'U' || (x == 'A' && y == 'A') || (x == 'D' && y == 'D')) c.kind = 'U';
        else if (x == 'R' || y == 'R') c.kind = 'R';
        else if (x == 'A' || y == 'A') c.kind = 'A';
        else if (x == 'D' || y == 'D') c.kind = 'D';
        else c.kind = 'M';
        state.changes.push_back(c);
    }
}

void parseNumstat(const std::string& out, State& state) {
    for (const std::string& line : lines(out)) {
        const size_t t1 = line.find('\t');
        const size_t t2 = t1 == std::string::npos ? std::string::npos : line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        const std::string a = line.substr(0, t1), r = line.substr(t1 + 1, t2 - t1 - 1);
        std::string path = line.substr(t2 + 1);
        // A rename reads "dir/{old => new}/f" or "old => new": the new name.
        if (const size_t brace = path.find('{'); brace != std::string::npos) {
            const size_t arrow = path.find(" => ", brace), close = path.find('}', brace);
            if (arrow != std::string::npos && close != std::string::npos)
                path = path.substr(0, brace) + path.substr(arrow + 4, close - arrow - 4) + path.substr(close + 1);
        } else if (const size_t arrow = path.find(" => "); arrow != std::string::npos) {
            path = path.substr(arrow + 4);
        }
        const bool binary = a == "-" || r == "-";
        for (Change& c : state.changes)
            if (c.path == path) {
                c.added = binary ? -1 : khy::toInt(a.c_str());
                c.removed = binary ? -1 : khy::toInt(r.c_str());
                if (!binary) {
                    state.added += c.added;
                    state.removed += c.removed;
                }
            }
    }
}

std::vector<Commit> parseLog(const std::string& out) {
    std::vector<Commit> log;
    for (const std::string& line : lines(out)) {
        std::vector<std::string> part;
        size_t from = 0;
        for (size_t at; (at = line.find('\x1f', from)) != std::string::npos; from = at + 1) part.push_back(line.substr(from, at - from));
        part.push_back(line.substr(from));
        if (part.size() < 4 || part[0].empty()) continue;
        log.push_back({ part[0], part[1], part[2], part[3] });
    }
    return log;
}

State read(const fs::path& folder, int logCount) {
    State s;
    if (!available()) {
        s.why = "Git is not installed on this computer (git-scm.com).";
        return s;
    }
    // "-- ." keeps every look to this folder: a game inside the engine's repository sees its own files only.
    const Run st = run(folder, { "status", "--porcelain=v1", "-b", "-uall", "--", "." });
    if (st.code != 0) {
        s.why = firstLine(st.out);
        return s;
    }
    s.repo = true;
    s.root = firstLine(run(folder, { "rev-parse", "--show-toplevel" }).out);
    s.prefix = prefixOf(folder);
    s.merging = merging(folder);
    parseStatus(st.out, s, s.prefix);
    // Line counts against the last commit (none yet: nothing to count against). New files count all their lines.
    if (run(folder, { "rev-parse", "--verify", "-q", "HEAD" }).code == 0)
        parseNumstat(run(folder, { "diff", "--no-ext-diff", "--no-textconv", "--numstat", "-M", "--relative", "HEAD", "--", "." }).out, s);
    for (Change& c : s.changes) {
        if (c.kind != '?') continue;
        std::ifstream in(folder / c.path, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (text.find('\0') != std::string::npos) {
            c.added = -1;
            continue;
        }
        c.added = int(std::count(text.begin(), text.end(), '\n')) + (!text.empty() && text.back() != '\n' ? 1 : 0);
        s.added += c.added;
    }
    s.log = parseLog(run(folder, { "log", "-n", std::to_string(logCount), "--format=%H%x1f%an%x1f%ad%x1f%s", "--date=format:%Y-%m-%d %H:%M", "--", "." }).out);
    for (const std::string& b : lines(run(folder, { "branch", "--format=%(refname:short)" }).out))
        if (!b.empty()) s.branches.push_back(b);
    return s;
}

std::string defaultIgnore() {
    return "# Made by Khymera Engine when Git was turned on. Edit it freely.\n"
           "# The engine's own notes, history and caches for this project:\n"
           ".khy/\n"
           "# Builds and exports:\n"
           "build/\n"
           "exports/\n"
           "*.tmp\n";
}

namespace {

// A commit needs a name and an e-mail. When this PC has none set, the project gets a local stand-in so the first
// commit works; the person can set their own any time (git config user.name ...).
bool ensureIdentity(const fs::path& folder) {
    if (!firstLine(run(folder, { "config", "user.email" }).out).empty()) return true;
    return run(folder, { "config", "user.name", "Khymera Engine user" }).code == 0 &&
           run(folder, { "config", "user.email", "kreative-kompas@localhost" }).code == 0;
}

} // namespace

bool init(const fs::path& folder, std::string* why) {
    if (!available()) {
        if (why) *why = "Git is not installed on this computer (git-scm.com).";
        return false;
    }
    if (const Run r = run(folder, { "init", "-q" }); r.code != 0) {
        fail(why, r, "git init failed");
        return false;
    }
    std::error_code ec;
    const fs::path ignore = folder / ".gitignore";
    if (!fs::exists(ignore, ec)) {
        khy::isolation::ofstream out(ignore, std::ios::binary);
        out << defaultIgnore();
    }
    ensureIdentity(folder);
    return commitAll(folder, "Start: the project as it was when Git was turned on", why);
}

bool commitAll(const fs::path& folder, const std::string& message, std::string* why) {
    if (const Run r = run(folder, { "add", "-A", "--", "." }); r.code != 0) {
        fail(why, r, "git add failed");
        return false;
    }
    ensureIdentity(folder);
    std::vector<std::string> args = { "commit", "-q", "-m", message.empty() ? std::string("Changes") : message };
    // Only this folder's changes; a merge is committed whole (Git allows no part of one).
    if (run(folder, { "rev-parse", "-q", "--verify", "MERGE_HEAD" }).code != 0) {
        args.push_back("--");
        args.push_back(".");
    }
    if (const Run r = run(folder, args); r.code != 0) {
        fail(why, r, "git commit failed");
        return false;
    }
    return true;
}

std::string diff(const fs::path& folder, const std::string& path) {
    const bool tracked = run(folder, { "ls-files", "--error-unmatch", "--", path }).code == 0;
    if (tracked) {
        const bool head = run(folder, { "rev-parse", "--verify", "-q", "HEAD" }).code == 0;
        Run r = run(folder, head ? std::vector<std::string>{ "diff", "--no-ext-diff", "--no-textconv", "--relative", "HEAD", "--", path }
                                  : std::vector<std::string>{ "diff", "--no-ext-diff", "--no-textconv", "--cached", "--relative", "--", path });
        return r.out;
    }
    std::ifstream in(folder / path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (text.find('\0') != std::string::npos) return "(a new picture, model or other binary file)\n";
    std::string out = "new file " + path + "\n";
    for (const std::string& l : lines(text)) out += "+" + l + "\n";
    return out;
}

bool merge(const fs::path& folder, const std::string& branch, std::string* why) {
    ensureIdentity(folder);
    if (const Run r = run(folder, { "merge", "--no-edit", branch }); r.code != 0) {
        fail(why, r, "the merge stopped");
        return false;
    }
    return true;
}

bool merging(const fs::path& folder) { return run(folder, { "rev-parse", "-q", "--verify", "MERGE_HEAD" }).code == 0; }

bool abortMerge(const fs::path& folder, std::string* why) {
    if (const Run r = run(folder, { "merge", "--abort" }); r.code != 0) {
        fail(why, r, "could not stop the merge");
        return false;
    }
    return true;
}

bool newBranch(const fs::path& folder, const std::string& name, std::string* why) {
    if (const Run r = run(folder, { "switch", "-c", name }); r.code != 0) {
        fail(why, r, "could not make the branch");
        return false;
    }
    return true;
}

bool switchBranch(const fs::path& folder, const std::string& name, std::string* why) {
    if (const Run r = run(folder, { "switch", name }); r.code != 0) {
        fail(why, r, "could not switch branch");
        return false;
    }
    return true;
}

} // namespace khy::git
