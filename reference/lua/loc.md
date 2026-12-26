# loc

Translations - the player's language, plurals, numbers and right-to-left text.

Localization (khy/Localization.h, docs/LOCALIZATION.md). A game's words live in
<game folder>/locales/*.json, one file a language, on top of the engine's own. loc.tr looks a
key up in the player's language, then its fallbacks, then gives the key itself (and remembers
it in loc.missing). {name} in a string is filled from the args table; numbers are written the
player's way. The ui.* functions already order right-to-left text for the screen.


## loc.display(text) -> text

Right-to-left text put in the order a screen draws it (ui.* already does this).

Only for text that goes somewhere other than ui.* (a texture, a log).
- `text` (string): Text
- returns `text` (string): In drawing order

## loc.has(key) -> has

True when some language has this key.

Without adding it to loc.missing().
- `key` (string): The string's key
- returns `has` (boolean): It is translated

## loc.language() -> code

The language code in use ("nl", "en", "es").

The player's choice, or the best match for the system's.
- returns `code` (string): A language code

## loc.languages() -> list

Every language there is, for a language menu (code, name, rtl, strings).

name is the language's own name for itself ("Nederlands").
- returns `list` (table[]): {code, name, rtl, strings} each

## loc.load(path) -> count, reason

Loads one language file or a folder of them; returns how many, or nil and why.

A relative path is looked for in the game's folder first. locales/ loads by itself.
- `path` (string): A .json file or a folder
- returns `count` (integer|nil): Files loaded
- returns `reason` (string|nil): What went wrong

## loc.missing() -> keys

The keys asked for that no language had - what is left to translate.

Every key loc.tr gave back as itself so far.
- returns `keys` (string[]): Keys

## loc.number(n, decimals?) -> text

A number written the player's way (1.234,5 or 1,234.5).

decimals left out writes as many as it needs.
- `n` (number): The number
- `decimals` (integer, optional): Places after the point
- returns `text` (string): The number as text

## loc.plural(key, n, args?) -> text

The form of a string for a count ("1 coin", "2 coins"); {n} is the count.

Each language has its own plural rules (one, few, many, other...).
- `key` (string): The string's key
- `n` (number): The count
- `args` (table, optional): More {name} values
- returns `text` (string): The right form

```lua
ui.text(hud, "coins", loc.plural("hud.coins", coins))
```

## loc.rtl() -> rtl

True when the language in use is written right to left (Arabic, Hebrew).

Lay menus out mirrored when it is.
- returns `rtl` (boolean): Right to left

## loc.select(key, choice, args?) -> text

The form of a string named by a choice ("male", "female"...), else "other".

For words that change with who or what is meant.
- `key` (string): The string's key
- `choice` (string): The form's name
- `args` (table, optional): {name} values
- returns `text` (string): The chosen form

## loc.set(code) -> ok

Switches the language; false when there is no such language.

Every ui text set through loc.tr afterwards uses it; redraw the menus.
- `code` (string): "nl"
- returns `ok` (boolean): It switched

## loc.tr(key, args?) -> text

A string in the player's language, with {name} filled from args.

Missing everywhere, it gives the key back and adds it to loc.missing().
- `key` (string): The string's key: "menu.start"
- `args` (table, optional): {name = value}; numbers are written the player's way
- returns `text` (string): The translated text

```lua
ui.text(hud, "greeting", loc.tr("hud.hello", {name = "Kees"}))
```
