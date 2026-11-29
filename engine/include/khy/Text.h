#pragma once

// Small string helpers games ask for.

#include <cstdio>
#include <string>
#include <string_view>

namespace khy {

// Equal, ignoring upper and lower case (ASCII): for the KHY_* environment choices and names typed by a player.
constexpr bool equalsNoCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const char x = (a[i] >= 'A' && a[i] <= 'Z') ? static_cast<char>(a[i] + ('a' - 'A')) : a[i];
        const char y = (b[i] >= 'A' && b[i] <= 'Z') ? static_cast<char>(b[i] + ('a' - 'A')) : b[i];
        if (x != y) return false;
    }
    return true;
}

// A number as text with six decimals ("2.000000"): what std::to_string(double) wrote up to C++23. C++26 changes
// std::to_string(float) to the shortest text ("2"), so anything that depends on the text (a key, a label, a script,
// a CSS value) writes it with this instead.
inline std::string floatText(double value) {
    char text[512];
    const int n = std::snprintf(text, sizeof text, "%f", value);
    return n <= 0 ? std::string() : std::string(text, static_cast<size_t>(n) < sizeof text ? static_cast<size_t>(n) : sizeof text - 1);
}

} // namespace khy
