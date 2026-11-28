#pragma once

#include <filesystem>
#include <string>
#include <vector>

// A project's Git, for the editor's Source Control panel (G151, docs/EDITOR.md "Source Control"). It runs the git
// program, as VS Code and GitHub Desktop do, and reads its machine-readable output (status --porcelain, diff
// --numstat, log with separators). Each call waits for git: run it off the UI thread (std::async). The parse
// functions are pure and tested (tests/test_git_repo.cpp).
namespace kke::git {

// One file that differs from the last commit.
struct Change {
    std::string path;      // relative to the repository, with /
    char kind = 'M';       // M changed, A added, D deleted, R renamed, ? new (not yet in Git), U conflict
    int added = 0;         // lines; -1 for a binary file
    int removed = 0;
};

// One commit.
struct Commit {
    std::string id;        // full hash
    std::string author;
    std::string when;      // "2026-11-28 15:04"
    std::string message;   // the first line
};

// What the panel and the status bar show.
struct State {
    bool repo = false;     // the folder is a Git repository
    std::string why;       // what went wrong (no git program, not a repository...)
    std::string branch;    // "" on a detached head
    int ahead = 0, behind = 0; // against its upstream, when it has one
    std::vector<Change> changes;
    int added = 0, removed = 0; // lines over all changes
    std::vector<Commit> log;    // newest first
    std::vector<std::string> branches;
};

// What one git run printed and how it ended (-1: git could not be started).
struct Run {
    int code = -1;
    std::string out;
};

// Runs `git -C folder args...` and waits.
Run run(const std::filesystem::path& folder, const std::vector<std::string>& args);
// Is the git program there?
bool available();
// Does the folder (or one above it) hold a Git repository?
bool isRepo(const std::filesystem::path& folder);
// Reads everything the panel shows (status, line counts, the newest `logCount` commits, branches).
State read(const std::filesystem::path& folder, int logCount = 50);
// git init, a .gitignore for an engine project when there is none, and a first commit of everything.
bool init(const std::filesystem::path& folder, std::string* why = nullptr);
// Adds every change (git add -A) and commits it with `message`.
bool commitAll(const std::filesystem::path& folder, const std::string& message, std::string* why = nullptr);
// Makes a branch here and switches to it.
bool newBranch(const std::filesystem::path& folder, const std::string& name, std::string* why = nullptr);
// Switches branch; git refuses while changes would be lost (the reason comes back in *why).
bool switchBranch(const std::filesystem::path& folder, const std::string& name, std::string* why = nullptr);
// The .gitignore a new engine project gets: the engine's own hidden folder, builds and exports stay out.
std::string defaultIgnore();

// Parsers (pure).
// `git status --porcelain=v1 -b` lines: the branch line ("## main...origin/main [ahead 1]") and one per file.
void parseStatus(const std::string& out, State& state);
// `git diff --numstat HEAD` lines ("12\t3\tpath", "-\t-\tpicture.png"): line counts onto the changes.
void parseNumstat(const std::string& out, State& state);
// `git log --format=%H%x1f%an%x1f%ad%x1f%s --date=format:%Y-%m-%d %H:%M` lines.
std::vector<Commit> parseLog(const std::string& out);

} // namespace kke::git
