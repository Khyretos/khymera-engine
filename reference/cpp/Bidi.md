# khy/Bidi.h

Right-to-left text for a UI that has no shaping engine of its own (docs/LOCALIZATION.md "Right to left"): the text a game stores is in logical order, the way it is typed and read aloud; a screen needs it in visual order, with Arabic letters in their joined forms. display() does both, from and to UTF-8, so it can sit between any string and any renderer.

- `enum class Direction : uint8_t`: The direction of text: automatic, left to right or right to left.
- `bool hasRtl(std::string_view utf8)`: True when the text holds any character that needs this (Hebrew, Arabic and their relatives): the fast check before doing any work.
- `std::string shapeArabic(std::string_view utf8)`: Arabic letters to their joined forms, still in logical order.
- `std::string toVisual(std::string_view utf8, Direction base = Direction::Auto)`: Logical order to visual order, line by line. `base` is the paragraph direction (Auto: the first strong letter decides, per line).
- `std::string display(std::string_view utf8, Direction base = Direction::Auto)`: shapeArabic then toVisual: what to hand to the renderer. Text without any right-to-left letter comes back unchanged (with `base` Auto); a left-to-right sentence in a right-to-left interface keeps its order too, and sits at the right-hand side by the renderer's text-align, not by this.
- `std::u32string decode(std::string_view utf8)`: UTF-8 <-> code points (invalid bytes become U+FFFD).
- `std::string encode(std::u32string_view text)`: and back to UTF-8
