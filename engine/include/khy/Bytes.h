#pragma once

// bytes(text): a string's bytes as unsigned char, for loops that hash text or
// ask <cctype> about it. `for (unsigned char c : text)` reads each char and
// changes its sign on the way in, which -Wsign-conversion rightly reports;
// `for (unsigned char c : khy::bytes(text))` reads them as they are.

#include <span>
#include <string_view>

namespace khy {

// The bytes of a string as unsigned characters.
inline std::span<const unsigned char> bytes(std::string_view text) {
    return { reinterpret_cast<const unsigned char*>(text.data()), text.size() }; // char and unsigned char may alias
}

// The number a byte holds when it holds a signed one (two's complement): 255
// is -1. For network and file fields that are int8_t or a raw byte. Reading
// an int8_t straight into an int is right too, but is also how a byte of
// text ends up negative, so clang-tidy asks for it to go through unsigned
// char first (bugprone-signed-char-misuse): this is that, once.
constexpr int int8Value(unsigned char byte) { return byte < 128 ? byte : byte - 256; }
constexpr int int8Value(signed char value) { return int8Value(static_cast<unsigned char>(value)); } // the same from a signed char

static_assert(int8Value(static_cast<unsigned char>(255)) == -1 && int8Value(static_cast<signed char>(-128)) == -128 && int8Value(static_cast<unsigned char>(127)) == 127);

} // namespace khy
