#pragma once

#include <exception>
#include <string>

namespace khy::jsonread {

// For readers that answer false and why. The JSON library throws where a field is of the wrong kind ("delay": "soon"), so a
// file with one wrong field ended the program instead of being refused with a reason. Such a reader's body is a try, and:
//     } catch (const std::exception& e) {
//         return jsonread::refused(error, e);
//     }
// Always false; `error` (may be null) becomes the reason, without the library's own "[json.exception...]" in front.
inline bool refused(std::string* error, const std::exception& e) {
    if (!error) return false;
    std::string why = e.what();
    if (const size_t end = why.find("] "); !why.empty() && why.front() == '[' && end != std::string::npos) why.erase(0, end + 2);
    *error = "a field of the wrong kind: " + why;
    return false;
}

// The text at `key`, or `fallback` where there is none or it is of another kind: for lists that skip what is damaged.
template <class Json>
std::string text(const Json& object, const char* key, const std::string& fallback = {}) {
    if (!object.is_object()) return fallback;
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->template get<std::string>() : fallback;
}

} // namespace khy::jsonread
