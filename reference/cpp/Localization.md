# khy/Localization.h

Translated text (docs/LOCALIZATION.md): string tables per language, plural forms by the Unicode CLDR rules, placeholders, locale numbers, a fallback chain, and right-to-left display (khy/Bidi.h).

- `class Localization`: Nested objects become dotted keys ("menu.start"). An object with an "other" key is a set of forms, picked by number (plural) or by a word (select: "male", "female", ...), not a namespace.
- `struct Language`: A language: its code, name and rules.
- `static Localization& get()`: The process-wide instance the engine and Lua use. Tests make their own.
- `[[nodiscard]] bool loadJson(std::string_view json, std::string* error = nullptr)`: ---- loading One language. A file for a language already loaded adds to it.
- `[[nodiscard]] bool loadFile(const std::string& path, std::string* error = nullptr)`: One language from a JSON file; false (and why, in `error`) when it can't be read or parsed.
- `int loadFolder(const std::string& folder, std::string* error = nullptr)`: Every *.json in the folder; returns how many loaded (errors, one line each, in `error`).
- `void clear()`: Forgets every loaded language and the missing-key list.
- `void setDefaultLanguage(const std::string& code)`: ---- the language The language every missing string falls back to before showing its key.
- `const std::string& defaultLanguage() const`: The language set by setDefaultLanguage().
- `bool setLanguage(const std::string& code)`: "pt-BR" finds "pt-BR", else "pt". False (and no change) when neither is loaded. "pseudo" is always there: every string stretched and accented, to see what a translation would do to a layout before there is one.
- `const std::string& language() const`: The language in use now ("en" until setLanguage() changes it).
- `bool rtl() const`: True when the language in use is written right to left.
- `std::vector<Language> languages() const`: Every loaded language, with its rules.
- `const Language* info(const std::string& code) const`: One loaded language's rules, or nullptr when it isn't loaded.
- `static std::vector<std::string> systemLanguages()`: The system's languages, most preferred first ("nl-NL", "en-US"): SDL's list, or the LC_ALL / LANG environment where SDL has none.
- `static std::string pick(const std::vector<std::string>& preferred, const std::vector<std::string>& available, const std::string& fallback)`: The first of `preferred` that `available` has (exactly, then without its region), else `fallback`.
- `bool useSystemLanguage()`: setLanguage(pick(systemLanguages(), ...)); what a game does at first start.
- `std::string tr(const std::string& key, const Args& args = {}) const`: ---- text The string, `{name}` filled from args ({{ and }} are braces). Missing: through the fallback chain, then the key itself (and it is remembered, see missingKeys()).
- `std::string plural(const std::string& key, double n, const Args& args = {}) const`: The plural form for n ("coins": one / other ...); {n} is n, written for the language.
- `std::string select(const std::string& key, const std::string& choice, const Args& args = {}) const`: The form named by `choice`, else "other".
- `bool has(const std::string& key) const`: True when the key has a string in the current language or one it falls back to.
- `std::string number(double n, int decimals = -1) const`: n written for the language: 1,234.5 / 1.234,5 / 1 234,5 / ١٬٢٣٤٫٥. decimals < 0: as many as it needs (up to 3).
- `std::string display(std::string_view logical) const`: Text ready for a screen with no bidi of its own (khy/Bidi.h): joined Arabic, visual order.
- `std::string logical(std::string_view displayed) const`: The logical order of a string display() made (what a screen reader must read: display order would be read backwards); the text itself when display() didn't make it or left it as it was. Remembers the last few thousand.
- `static std::string pluralCategory(const std::string& language, double n)`: The CLDR plural category of n: "zero", "one", "two", "few", "many" or "other".
- `static std::string pseudo(std::string_view text)`: text stretched by about a third, letters accented, [brackets] round it, {placeholders} intact.
- `std::vector<std::string> missingKeys() const`: ---- checking a translation Keys asked for that no language had, since clear() or the last forgetMissing().
- `void forgetMissing()`: Empties the list missingKeys() returns.
- `std::vector<std::string> untranslated(const std::string& code) const`: Keys of the default language that `code` does not have.
- `std::vector<std::string> placeholderProblems(const std::string& code) const`: Placeholders of a string ({name}) that a translation of it lost or invented; one line each.
- `int onChange(std::function<void()> callback)`: ---- change Called after setLanguage() changes the language (the UI re-translates). Returns an id.
- `void removeOnChange(int id)`: Stops calling the callback onChange() returned `id` for.
