# khy/Bytes.h

bytes(text): a string's bytes as unsigned char, for loops that hash text or ask <cctype> about it. `for (unsigned char c : text)` reads each char and changes its sign on the way in, which -Wsign-conversion rightly reports; `for (unsigned char c : khy::bytes(text))` reads them as they are.

- `inline std::span<const unsigned char> bytes(std::string_view text)`: The bytes of a string as unsigned characters.
- `constexpr int int8Value(unsigned char byte)`: The number a byte holds when it holds a signed one (two's complement): 255 is -1. For network and file fields that are int8_t or a raw byte. Reading an int8_t straight into an int is right too, but is also how a byte of text ends up negative, so clang-tidy asks for it to go through unsigned char first (bugprone-signed-char-misuse): this is that, once.
- `constexpr int int8Value(signed char value)`: the same from a signed char
