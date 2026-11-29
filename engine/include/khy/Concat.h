#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace khy {

// Joins its pieces (strings, string views, C strings) into one string,
// sized once: `a + b + c` makes a new string for each +, which adds up in
// a loop. concat(where, ": ", why) reads like the sum it replaces.
template <typename... Parts> std::string concat(const Parts&... parts) {
    const std::string_view views[] = { std::string_view(parts)... };
    size_t size = 0;
    for (const std::string_view v : views) size += v.size();
    std::string out;
    out.reserve(size);
    for (const std::string_view v : views) out.append(v);
    return out;
}

// Appends its pieces to out, growing it once: `out += a + b + c` without
// the strings in between.
template <typename... Parts> void append(std::string& out, const Parts&... parts) {
    const std::string_view views[] = { std::string_view(parts)... };
    size_t size = out.size();
    for (const std::string_view v : views) size += v.size();
    out.reserve(size);
    for (const std::string_view v : views) out.append(v);
}

} // namespace khy
