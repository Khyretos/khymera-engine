#pragma once

// bytes(text): a string's bytes as unsigned char, for loops that hash text or
// ask <cctype> about it. `for (unsigned char c : text)` reads each char and
// changes its sign on the way in, which -Wsign-conversion rightly reports;
// `for (unsigned char c : kke::bytes(text))` reads them as they are.

#include <span>
#include <string_view>

namespace kke {

inline std::span<const unsigned char> bytes(std::string_view text) {
    return { static_cast<const unsigned char*>(static_cast<const void*>(text.data())), text.size() };
}

} // namespace kke
