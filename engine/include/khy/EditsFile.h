#pragma once

#include "khy/Isolation.h"

#include <filesystem>
#include <string>

namespace khy {

// Saves one of the editor's edits files (zones, clips, cloth, hair, wires), unless the file there now has a fault. A file
// with a typo isn't used, only warned about in the log, so the panel starts empty; its next Save then wrote only the new
// edits and the rest was gone (code review R6). The fault is mended in the file first. `Edits` has load(file, error) and
// toJson().
template <class Edits, class File>
[[nodiscard]] bool saveEditsFile(const Edits& edits, const File& file, std::string* error) {
    const std::filesystem::path& path = file;
    std::error_code ec;
    if (std::filesystem::is_regular_file(path, ec) && std::filesystem::file_size(path, ec) > 0) {
        Edits there;
        if (std::string why; !there.load(file, &why)) {
            if (error) *error = path.filename().string() + " has a fault, so saving would overwrite it: " + why + ". Fix the file first.";
            return false;
        }
    }
    return isolation::saveWhole(path, edits.toJson(), error);
}

} // namespace khy
