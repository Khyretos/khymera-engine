# khy/GitRepo.h

A project's Git, for the editor's Source Control panel (G151, docs/EDITOR.md "Source Control"). It runs the git program, as VS Code and GitHub Desktop do, and reads its machine-readable output (status --porcelain, diff numstat, log with separators). Each call waits for git: run it off the UI thread (std::async). The parse functions are pure and tested (tests/test_git_repo.cpp).

- `struct Change`: One file that differs from the last commit.
- `struct Commit`: One commit.
- `struct State`: What the panel and the status bar show.
- `struct Run`: What one git run printed and how it ended (-1: git could not be started).
- `bool startsProgram(const std::string& key, const std::string& value)`: Would this setting of a repository's own .git/config make git start a program that the repository chose (a filter, a merge driver, a signing program...)? `key` as `git config --list` prints it. Pure. What Git LFS writes is fine.
- `std::string refusal(const std::filesystem::path& folder)`: Why git may not be used on this folder's repository, in plain words; "" when it may. A project from someone else can come with its own .git, and settings in there make git start programs or write in another folder (code review R61). Reads settings only.
- `Run run(const std::filesystem::path& folder, const std::vector<std::string>& args)`: Runs `git -C folder args...` and waits, unless refusal() says no (code -1, the reason in `out`). The repository's own file watcher, hooks and signature check are off, submodules are left alone, and git talks to no server.
- `bool available()`: Is the git program there?
- `bool hasRepo(const std::filesystem::path& folder)`: Is there a .git in the folder or one above it? Looks at the disk only and starts nothing: safe on a project from anyone.
- `bool isRepo(const std::filesystem::path& folder)`: Does the folder (or one above it) hold a Git repository? Asks git.
- `std::string prefixOf(const std::filesystem::path& folder)`: Where the folder sits in its repository: "games/duel/" for a game inside the engine's repository, "" at its top.
- `State read(const std::filesystem::path& folder, int logCount = 50)`: Reads everything the panel shows (status, line counts, the newest `logCount` commits, branches). A folder inside a bigger repository (a game or demo in the engine's own) gets its own part only: its changes, with paths relative to it, and the commits that touched it; branches are the repository's.
- `bool init(const std::filesystem::path& folder, std::string* why = nullptr)`: git init, a .gitignore for an engine project when there is none, and a first commit of everything.
- `bool commitAll(const std::filesystem::path& folder, const std::string& message, std::string* why = nullptr)`: Adds every change in the folder (git add -A -- .) and commits it with `message`; nothing outside the folder goes in. During a merge it finishes the merge (Git commits a merge whole).
- `std::string diff(const std::filesystem::path& folder, const std::string& path)`: What changed in one file since the last commit, as `git diff` shows it (`path` relative to the folder). A file new to Git shows all its lines added.
- `bool merge(const std::filesystem::path& folder, const std::string& branch, std::string* why = nullptr)`: Merges `branch` into the current branch. False on a conflict too: the files both sides changed are then marked U, and Commit all finishes the merge once they are fixed (or abortMerge goes back).
- `bool merging(const std::filesystem::path& folder)`: A merge is under way (State::merging, asked by itself).
- `bool abortMerge(const std::filesystem::path& folder, std::string* why = nullptr)`: Stops a merge that stopped on a conflict: everything as it was before it.
- `bool newBranch(const std::filesystem::path& folder, const std::string& name, std::string* why = nullptr)`: Makes a branch here and switches to it.
- `bool switchBranch(const std::filesystem::path& folder, const std::string& name, std::string* why = nullptr)`: Switches branch; git refuses while changes would be lost (the reason comes back in *why).
- `std::string defaultIgnore()`: The .gitignore a new engine project gets: the engine's own hidden folder, builds and exports stay out.
- `void parseStatus(const std::string& out, State& state, const std::string& prefix = {})`: Parsers (pure). `git status --porcelain=v1 -b` lines: the branch line ("## main...origin/main [ahead 1]") and one per file. `prefix`: the folder's place in the repository (prefixOf); paths come back relative to the folder.
- `void parseNumstat(const std::string& out, State& state)`: `git diff --numstat HEAD` lines ("12\t3\tpath", "-\t-\tpicture.png"): line counts onto the changes.
- `std::vector<Commit> parseLog(const std::string& out)`: `git log --format=%H%x1f%an%x1f%ad%x1f%s --date=format:%Y-%m-%d %H:%M` lines.
