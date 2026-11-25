#include "kke/UiPages.h"
#include "kke/Isolation.h"

#include "kke/DevTools.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace kke::uipages {

std::string sourcePath(std::string_view name) {
    if constexpr (!dev::kEnabled) return {};
#ifdef KKE_UI_SOURCE_DIR
    if (!embedded(name)) return {};
    const std::filesystem::path file = std::filesystem::path(KKE_UI_SOURCE_DIR) / (std::string(name) + ".rml");
    std::error_code ec;
    if (std::filesystem::is_regular_file(file, ec)) return file.generic_string();
#endif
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
