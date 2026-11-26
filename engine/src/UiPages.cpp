#include "kke/UiPages.h"
#include "kke/Isolation.h"

#include "kke/DevTools.h"
#include "kke/RuntimeFolder.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace kke::uipages {

std::string sourcePath(std::string_view name) {
    if constexpr (!dev::kEnabled) return {};
    if (!embedded(name)) return {};
    // runtime/ui/<name>.rml, the build's copy of engine/ui/<name>.rml (R7: never the source checkout, which is
    // outside the program's own folders and would make every game that shows a menu fail the isolation audit).
    const char* base = runtimeBasePath();
    if (!base) return {};
    const std::filesystem::path file = std::filesystem::path(base) / "ui" / (std::string(name) + ".rml");
    std::error_code ec;
    if (std::filesystem::is_regular_file(file, ec)) return file.generic_string();
    return {};
}

std::string text(std::string_view name) {
    if (const std::string path = sourcePath(name); !path.empty()) {
        isolation::ifstream in(path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        if (in && !ss.str().empty()) return ss.str();
    }
    const char* built = embedded(name);
    return built ? std::string(built) : std::string();
}

} // namespace kke::uipages
