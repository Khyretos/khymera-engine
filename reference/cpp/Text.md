# khy/Text.h

Small string helpers games ask for.

- `constexpr bool equalsNoCase(std::string_view a, std::string_view b)`: Equal, ignoring upper and lower case (ASCII): for the KHY_* environment choices and names typed by a player.
- `inline std::string floatText(double value)`: A number as text with six decimals ("2.000000"): what std::to_string(double) wrote up to C++23. C++26 changes std::to_string(float) to the shortest text ("2"), so anything that depends on the text (a key, a label, a script, a CSS value) writes it with this instead.
