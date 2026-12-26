# khy/Parse.h

Reading numbers from text that may be wrong: an environment variable, a command line, a field in a file. Each function says what it does when the text is not a number (the fallback), so a typo is never read as a zero by accident the way std::atoi does it, and no function throws. Whitespace in front and a '+' are accepted; text after the number is ignored ("12px" is 12, "px" is the fallback).

- `[[nodiscard]] std::optional<T> parseNumber(std::string_view text)`: The number at the start of `text`, or nothing when there is none.
- `[[nodiscard]] std::optional<T> takeNumber(std::string_view& text)`: Reads one number off the front of `text` and moves `text` past it; nothing (and `text` unchanged) when there is none. Reading "3,4,5" is takeNumber, takeChar(',') three times.
- `inline bool takeChar(std::string_view& text, char c)`: Moves `text` past `c` when it starts with it (after spaces); false when it does not.
- `inline int parseFloats(const char* text, float* out, int count, char separator = '')`: Reads up to `count` numbers separated by `separator` ("1.5,2,3") into `out`; how many it read. Stops at the first thing that is not a number, so "1,2,x" gives 2.
- `int readNumbers(std::string_view text, char separator, T&... out)`: Reads one number per `out` from the front of `text`, separated by `separator` (' ' is any number of spaces and tabs): readNumbers("640x480", 'x', w, h) is 2. Returns how many it read; the ones after that keep their value.
- `[[nodiscard]] inline bool parseHexColor(std::string_view text, int& r, int& g, int& b)`: "#rrggbb" as three 0-255 numbers; false when the text is not that.
- `inline int toInt(const char* text, int fallback = 0)`: The text as an int; `fallback` when it is not a number or is null.
- `inline int64_t toInt64(const char* text, int64_t fallback = 0)`: The text as a 64-bit int; `fallback` when it is not a number or is null.
- `inline float toFloat(const char* text, float fallback = 0.0f)`: The text as a float; `fallback` when it is not a number or is null.
- `inline double toDouble(const char* text, double fallback = 0.0)`: The text as a double; `fallback` when it is not a number or is null.
