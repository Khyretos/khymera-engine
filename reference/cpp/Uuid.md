# khy/Uuid.h

Uuid: the id every asset and every placed thing carries (task 234, docs/UUIDS.md).

- `struct Uuid`: A 128-bit id: two halves, with text conversion and parsing (see above).
- `bool isNil() const`: The all-zero id: "no id yet".
- `static Uuid make()`: A new random id (version 4).
- `static Uuid derive(const Uuid& parent, std::string_view name)`: The id this name gets under this parent: same inputs, same id, on every machine (version 8, custom).
- `std::string str() const`: "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx" (lower case).
- `[[nodiscard]] static std::optional<Uuid> parse(std::string_view text)`: Reads the 36-character form (either case); nullopt for anything else, including the nil id.
- `static bool looks(std::string_view text)`: True when `text` is a UUID in the 36-character form.
