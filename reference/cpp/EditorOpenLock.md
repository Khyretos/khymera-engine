# khy/EditorOpenLock.h

Which editor has a game open (tester usability log 19 Dec row 33: Projects > Open in editor started a second editor on the same game, and two editors on one folder overwrite each other's saves). An editor that opens a game writes <game>/.khy/editor-open.json with its process number; another editor about to open that game reads it and asks first. A file left by an editor that is gone (a crash, a kill) counts as free.

- `std::filesystem::path lockFile(const std::filesystem::path& gameDir)`: The file in a game folder.
- `bool claim(const std::filesystem::path& gameDir, std::string* why = nullptr)`: This process takes the game (writes the file); false with `why` when it can't be written.
- `void release(const std::filesystem::path& gameDir)`: Lets it go: removes the file when this process wrote it (another editor's is left alone).
- `long heldBy(const std::filesystem::path& gameDir)`: The process number of another editor that has the game open now; 0 when none (no file, this process's own, or one whose process is gone).
- `long ownProcess()`: This process's number.
- `bool processRuns(long pid)`: Whether a process with this number runs now.
