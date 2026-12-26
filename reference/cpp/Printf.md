# khy/Printf.h

printf-style formatting into a std::string, with the format string checked by the compiler against the arguments (-Wformat). Use it instead of a helper that hands its own `const char*` parameter to snprintf: the compiler can't check that one, and a "%d" given a double is undefined behaviour.

- `KHY_PRINTF(1, 2) std::string formatf(const char* format, ...)`: Formats like printf into a std::string, checked by the compiler.
