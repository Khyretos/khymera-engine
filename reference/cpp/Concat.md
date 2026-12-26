# khy/Concat.h

Joins its pieces (strings, string views, C strings) into one string, sized once: `a + b + c` makes a new string for each +, which adds up in a loop. concat(where, ": ", why) reads like the sum it replaces.

- `std::string concat(const Parts&... parts)`: Joins its pieces (strings, string views, C strings) into one string, sized once: `a + b + c` makes a new string for each +, which adds up in a loop. concat(where, ": ", why) reads like the sum it replaces.
- `void append(std::string& out, const Parts&... parts)`: Appends its pieces to out, growing it once: `out += a + b + c` without the strings in between.
