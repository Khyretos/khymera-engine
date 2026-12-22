#pragma once

// Reading numbers from text that may be wrong: an environment variable, a command line, a field in a file. Each
// function says what it does when the text is not a number (the fallback), so a typo is never read as a zero by
// accident the way std::atoi does it, and no function throws. Whitespace in front and a '+' are accepted; text after
// the number is ignored ("12px" is 12, "px" is the fallback).

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <system_error>
#include <string_view>
#include <type_traits>

namespace khy {

// The number at the start of `text`, or nothing when there is none.
template <class T>
[[nodiscard]] std::optional<T> parseNumber(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\n' || text.front() == '\r')) text.remove_prefix(1);
    if (!text.empty() && text.front() == '+') text.remove_prefix(1);
    T value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end == text.data()) return std::nullopt;
    return value;
}

// Reads one number off the front of `text` and moves `text` past it; nothing (and `text` unchanged) when there is none.
// Reading "3,4,5" is takeNumber, takeChar(',') three times.
template <class T>
[[nodiscard]] std::optional<T> takeNumber(std::string_view& text) {
    std::string_view rest = text;
    while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.remove_prefix(1);
    if (!rest.empty() && rest.front() == '+') rest.remove_prefix(1);
    T value{};
    const auto [end, error] = std::from_chars(rest.data(), rest.data() + rest.size(), value);
    if (error != std::errc{} || end == rest.data()) return std::nullopt;
    text = rest.substr(static_cast<size_t>(end - rest.data()));
    return value;
}

// Moves `text` past `c` when it starts with it (after spaces); false when it does not.
inline bool takeChar(std::string_view& text, char c) {
    std::string_view rest = text;
    while (!rest.empty() && rest.front() == ' ') rest.remove_prefix(1);
    if (rest.empty() || rest.front() != c) return false;
    text = rest.substr(1);
    return true;
}

// Reads up to `count` numbers separated by `separator` ("1.5,2,3") into `out`; how many it read. Stops at the first
// thing that is not a number, so "1,2,x" gives 2.
inline int parseFloats(const char* text, float* out, int count, char separator = ',') {
    if (!text) return 0;
    std::string_view rest = text;
    int read = 0;
    while (read < count) {
        if (read > 0 && !takeChar(rest, separator)) break;
        const std::optional<float> value = takeNumber<float>(rest);
        if (!value) break;
        out[read++] = *value;
    }
    return read;
}

// Reads one number per `out` from the front of `text`, separated by `separator` (' ' is any number of spaces and tabs):
// readNumbers("640x480", 'x', w, h) is 2. Returns how many it read; the ones after that keep their value.
template <class... T>
int readNumbers(std::string_view text, char separator, T&... out) {
    int read = 0;
    bool more = true;
    const auto one = [&](auto& value) {
        if (!more) return;
        if (read > 0 && separator != ' ' && !takeChar(text, separator)) {
            more = false;
            return;
        }
        const auto number = takeNumber<std::remove_reference_t<decltype(value)>>(text);
        if (!number) {
            more = false;
            return;
        }
        value = *number;
        ++read;
    };
    (one(out), ...);
    return read;
}

// "#rrggbb" as three 0-255 numbers; false when the text is not that.
[[nodiscard]] inline bool parseHexColor(std::string_view text, int& r, int& g, int& b) {
    if (text.size() != 7 || text[0] != '#') return false;
    int channels[3] = {};
    for (int i = 0; i < 3; ++i) {
        int value = 0;
        const auto [end, error] = std::from_chars(text.data() + 1 + 2 * i, text.data() + 3 + 2 * i, value, 16);
        if (error != std::errc{} || end != text.data() + 3 + 2 * i) return false;
        channels[i] = value;
    }
    r = channels[0];
    g = channels[1];
    b = channels[2];
    return true;
}

// The text as an int; `fallback` when it is not a number or is null.
inline int toInt(const char* text, int fallback = 0) { return text ? parseNumber<int>(text).value_or(fallback) : fallback; }
// The text as a 64-bit int; `fallback` when it is not a number or is null.
inline int64_t toInt64(const char* text, int64_t fallback = 0) { return text ? parseNumber<int64_t>(text).value_or(fallback) : fallback; }
// The text as a float; `fallback` when it is not a number or is null.
inline float toFloat(const char* text, float fallback = 0.0f) { return text ? parseNumber<float>(text).value_or(fallback) : fallback; }
// The text as a double; `fallback` when it is not a number or is null.
inline double toDouble(const char* text, double fallback = 0.0) { return text ? parseNumber<double>(text).value_or(fallback) : fallback; }

} // namespace khy
