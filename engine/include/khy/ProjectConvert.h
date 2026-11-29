#pragma once

// ProjectConvert: brings a project made before the engine was renamed (kke -> khy, 2026-11-29) onto the new name.
//
// The rename left no aliases, so an old project's scripts that call kke.* (and data that says KKE_*) stop working.
// The editor offers "Convert to Khymera (khy)" when it opens such a project; nothing changes until it is pressed.
// Converting uses the rules of the repository's own rename (handoff/khy_rename.py):
//   - "kke" becomes "khy" when no lowercase letter is before it (Dutch words and names stay), and also after "lib"
//     and after an escape "\n" / "\t";
//   - "KKE" becomes "KHY" when no uppercase letter is before it, and also after "D" (-DKKE_*);
//   - "Kke" always becomes "Khy".
// The same rule renames files and folders. Only text files are rewritten; the project's own .khy folder (its id,
// history and snapshots) and .git are left alone. Every file that changes is copied first, as it was, to
// .khy/before-khy/<time>/, so the conversion can be undone.

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace khy::project {

// One rename rule applied to a whole text: the kke -> khy swap described above.
std::string swapOldEngineName(const std::string& text);

// How many times the swap changes `text`.
int countOldEngineName(const std::string& text);

// One file that uses the old name: its path inside the project and how many places in it change.
struct OldNameFile {
    std::string file; // project-relative, forward slashes, the name it has now
    int hits = 0;     // places in the text that change (0 for a file that is only renamed)
};

// What uses the old name in a project folder.
struct OldNames {
    std::vector<OldNameFile> files;                           // text files whose content changes
    std::vector<std::pair<std::string, std::string>> renames; // files and folders whose name changes (old, new), deepest first
    int hits = 0;                                             // all places in all files
    // True when something would change.
    bool any() const { return !files.empty() || !renames.empty(); }
};

// Looks over a project folder for the old engine name. Reads only.
OldNames findOldEngineName(const std::filesystem::path& projectDir);

// What converting did.
struct ConvertResult {
    bool ok = false;
    std::string error;                  // why not, when !ok
    std::filesystem::path backup;       // the folder with the originals of every changed file (project-relative paths inside)
    OldNames changed;                   // what was changed
};

// Converts a project folder: copies each file that changes to the backup, renames paths, rewrites texts.
ConvertResult convertOldEngineName(const std::filesystem::path& projectDir);

// Undoes a conversion: renames paths back and puts every backed-up file back. False (and why) when it cannot.
bool undoConvertOldEngineName(const std::filesystem::path& projectDir, const ConvertResult& done, std::string* error = nullptr);

} // namespace khy::project
