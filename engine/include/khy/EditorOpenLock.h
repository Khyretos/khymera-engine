#pragma once

#include <filesystem>
#include <string>

namespace khy::editorlock {

// Which editor has a game open (tester usability log 19 Dec row 33: Projects > Open in editor started a second editor
// on the same game, and two editors on one folder overwrite each other's saves). An editor that opens a game writes
// <game>/.khy/editor-open.json with its process number; another editor about to open that game reads it and asks
// first. A file left by an editor that is gone (a crash, a kill) counts as free.

// The file in a game folder.
std::filesystem::path lockFile(const std::filesystem::path& gameDir);
// This process takes the game (writes the file); false with `why` when it can't be written.
bool claim(const std::filesystem::path& gameDir, std::string* why = nullptr);
// Lets it go: removes the file when this process wrote it (another editor's is left alone).
void release(const std::filesystem::path& gameDir);
// The process number of another editor that has the game open now; 0 when none (no file, this process's own, or one
// whose process is gone).
long heldBy(const std::filesystem::path& gameDir);
// This process's number.
long ownProcess();
// Whether a process with this number runs now.
bool processRuns(long pid);

} // namespace khy::editorlock
