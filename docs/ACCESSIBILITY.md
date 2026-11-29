# Accessibility: letting more people play

Switches the player turns on, read by the engine and by games, none of which
changes the rules. They live under **Language and accessibility** on the
Settings page and in `EngineSettings` (`text` and `accessibility`), and apply
the moment they change.

| Switch | What it does |
|---|---|
| Language | [LOCALIZATION.md](LOCALIZATION.md): text in the player's language, right to left where it reads that way. |
| Subtitles, size | Captions for speech and sound (below): bottom of the screen, 0.75x to 2.5x, with a box of the player's choosing behind them. |
| Menu and HUD size | `graphics.uiScale`, 0.5x to 2.5x: every document scales (it already existed). |
| Colour-blind mode, strength | Protanopia, deuteranopia or tritanopia: colours shifted so the ones a person can't tell apart, can be. |
| High contrast | Documents get the class `high-contrast`; a menu's RCSS says what that means (`.high-contrast .item { ... }`). |
| Reduce motion | No screen shake (`camera.shake`), no motion blur. A game reads `accessibility.reduceMotion()` for its own sway, bob and flashes. |
| Screen reader | The UI is exposed to Orca, Narrator, NVDA and VoiceOver; without one, menu focus and captions are spoken (below). |

Remapping every action and a controller, glyphs for the device in hand and
the sound visualizer are in INPUT.md and AUDIO.md.

## Captions

```lua
subtitles.say("Over here!", { speaker = "Mira" })              -- shown for as long as it takes to read
subtitles.say("door slams", { kind = "sound" })                -- [door slams], italic
subtitles.say("@dialogue.mira_1", { speaker = "Mira", duration = 4 })
```

`khy::Subtitles` ([khy/Subtitles.h](../engine/include/khy/Subtitles.h)) is the
queue: a caption stays 1.2 s plus 1/17 s a character (1.5 to 12 s), the same
words again renew it instead of stacking, the newest three show. `UiModule`
draws them in its own document, so every game with a UI has them. The text is
localized like any other (English text with an entry, or `@key`) and a speaker
is too. Off in the settings, `say` does nothing.

## Colour correction

The three modes are the daltonisation of Machado, Oliveira and Fernandes
(2009): what a person with that deficiency can't see (the difference between
the picture and their simulated view) is added back into the channels they
can. It is one 3x3 matrix per pixel in the tone-map pass
(`engine/shaders/tonemap_post.frag`), after the look and grade, before the sRGB
encode: spatial, nothing temporal. Greys stay grey. Strength 0.5 is half the
shift. It is a correction, not a cure, and not a simulation: to see what a
colour-blind player sees, test with a simulation tool.
`KHY_COLORBLIND=deuteranopia` forces a mode for a screenshot.

## Screen reader

The game UI is exposed to the platform's screen reader, so a blind player can
use the menus with the tools they already know:

- **The tree** (khy/UiAccess.h): every visible RmlUi document becomes a
  node, and inside it the controls and text a screen reader needs: buttons,
  links, tabs, check boxes and radio buttons (ticked or not), sliders (value,
  range, step), text fields (their text, never a password's), lists (the
  choice), headings (with level), images (`alt`), progress bars and plain
  text, each with its name and place on screen, and the focused one marked.
  Names come from `aria-label`, then `alt` / `title`, then the element's own
  text, and for a field from its `<label for>` or the text just before it (a
  settings row). An element with `data-event-click`, `onclick` or `tab-index:
  auto` counts as a button. Markup can say more: `role="button"` (checkbox,
  radio, slider, link, heading, tab, dialog, alert, img, group, label),
  `aria-label`, `aria-hidden="true"`, `aria-checked`, `aria-valuenow`.
- **The bridge** (khy/AccessKitBridge.h): AccessKit hands that tree to AT-SPI
  on Linux (Orca), UI Automation on Windows (Narrator, NVDA, JAWS) and
  NSAccessibility on macOS (VoiceOver). It is rebuilt when focus moves and
  about six times a second otherwise, and only what changed is sent, and only
  once a screen reader has asked. The screen reader can move focus, press
  buttons, tick boxes, move sliders and type into fields; the engine does it
  on the main thread. Announcements (`announce`, captions) go to a live
  region, so the screen reader says them in its own voice. AccessKit is Rust:
  it is built when cargo is installed (`KHY_ENABLE_ACCESSKIT`,
  build-setup/cmake/accesskit.cmake).
- **Without a screen reader** (or without AccessKit in the build), with the
  Screen reader switch on, the engine speaks itself: each focus change as
  "Start game, button", "Music volume, slider, 80", "Subtitles, check box,
  checked", and every caption. The voice is the system's: `spd-say`
  (speech-dispatcher) on Linux, `say` on macOS, SAPI (the Windows voices) on
  Windows. The engine checks for it once at start (`spd-say --version`) with
  the program's output sent to nowhere, so its version and licence text never
  land in the terminal; the log gets one line of our own instead
  (`speech: spd-say found ...` or `speech: no spd-say ...`). A game can
  install its own with `setAnnouncer`. The role words can
  be translated with the keys `a11y.role.button`, `a11y.role.check_box`,
  `a11y.role.checked`, `a11y.role.not_checked`, `a11y.role.unavailable`, and so
  on.

`Accessibility::announce(text, interrupt)` / `accessibility.announce(text)`
says something without moving focus ("Saved", "Round 2").

- **Android** (TalkBack): AccessKit's Android adapter wants a View of its
  own, and the game draws into SDL's surface, so the engine does it itself.
  engine/src/AndroidAccess.cpp keeps the tree as text, and
  build-setup/android/java/.../KhyAccessibility.java shows it to Android as virtual views
  of the surface (an `AccessibilityNodeProvider`): roles as Android class
  names, check state, slider range, the focused node, explore by touch.
  TalkBack's actions (focus, click, scroll forward/back on a slider, set text)
  come back as the same actions as on a PC. It looks for changes five times a
  second while TalkBack is on and once a second otherwise.
- **Right-to-left text** (Arabic, Hebrew): RmlUi draws it reordered for
  display, so the tree takes each text back in logical (reading) order
  (`Localization::logical`). A screen reader reads it the right way round.

**Not done:** the tree of an in-game world (only the UI is exposed).

Tested in `tests/test_accessibility.cpp` (the matrices, the hook, the
caption timing) and by screenshot (docs/LOCALIZATION.md shows the menus).
