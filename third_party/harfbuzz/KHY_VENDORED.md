# HarfBuzz in khy

From https://github.com/harfbuzz/harfbuzz, release 15.1.0, MIT ("Old MIT",
COPYING; AUTHORS).

Kept: `src/` (the library's sources and headers, `OT/` and `graph/`). Left
out: the tests (`test*.cc`), `main.cc`, the build files, docs and utilities.
Unchanged. Built as one unit (`src/harfbuzz.cc`) into `khy_harfbuzz` with
`HAVE_FREETYPE`, for the game UI's font engine (external/rmlui-harfbuzz,
docs/LOCALIZATION.md "Fonts").

Vendored rather than fetched: CI builds fetch through mirrors of each
dependency, and this one is small enough to keep in the tree.

## Updating

1. From the new release's `src/`: every `*.cc`, `*.h`, `*.hh` except
   `test*.cc` and `main.cc`, plus the folders `OT/` and `graph/`. Delete the
   old `src/` first, so files the release dropped go too. `COPYING` and
   `AUTHORS` from the release root.
2. Every `#include "..."` in `src/harfbuzz.cc` must have its file here.
3. Compare the shaper's output before trusting it: shape the same strings
   with every font in assets/fonts on the old and the new release and diff
   glyph ids, clusters, offsets and advances (11.2.1 to 15.1.0: 17 sample
   strings in 15 scripts x 25 fonts x kerning on and off = 850 lines, no
   difference; about 15% less time per glyph).
