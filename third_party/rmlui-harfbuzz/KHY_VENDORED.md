# RmlUi HarfBuzz font engine in khy

From https://github.com/mikke89/RmlUi, release 6.3, `Samples/basic/harfbuzz/src`
(the sample's font engine; its `main.cpp` left out). MIT (LICENSE.txt).

Changed for khy (each change marked `KHY:` in the source):

- KhyFreeTypeBridge.h/.cpp: the few RmlUi Core internals the sample used
  (its FreeType interface, `ComputeProperty`), copied here, because RmlUi is a
  DLL on Windows and does not export them.
- Script runs: a string is split into runs of one script (Common and
  Inherited characters join their neighbours) and each run is shaped with
  its own script's rules, so "Score नमस्ते 日本" shapes the Devanagari as
  Devanagari.
- Left to right: khy::bidi::display has already joined Arabic and put
  right-to-left text in display order, so it is laid out as it stands and
  not reshaped (no ligatures of letters that only meet in display order).
  `dir: rtl` still hands the whole job to HarfBuzz.
- Fallback fonts: the stretch of letters the main face has no glyph for is
  shaped as one piece by the fallback face that has them all (a Devanagari
  conjunct spans several clusters), with the fallback face's own offsets and
  advance; emoji, punctuation and right-to-left letters keep to one cluster.
  A stretch no face covers falls back letter by letter, and is remembered.
- Mark offsets: HarfBuzz's y offsets point up, the screen's down.
- A leaked HarfBuzz buffer freed.
- Glyphs first met while drawing (contextual alternates that word-by-word measuring never shaped) update the
  layers and the string is drawn again, instead of drawing as gaps (KD "Good l  k!", 2026-12-06).

Built as `khy_rmlui_harfbuzz`; the engine uses it through khy/UiText.h.
