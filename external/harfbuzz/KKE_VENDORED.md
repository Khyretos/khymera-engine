# HarfBuzz in kke

From https://github.com/harfbuzz/harfbuzz, release 11.2.1, MIT ("Old MIT",
COPYING; AUTHORS).

Kept: `src/` (the library's sources and headers, `OT/` and `graph/`). Left
out: the tests (`test*.cc`), `main.cc`, the build files, docs and utilities.
Unchanged. Built as one unit (`src/harfbuzz.cc`) into `kke_harfbuzz` with
`HAVE_FREETYPE`, for the game UI's font engine (external/rmlui-harfbuzz,
docs/LOCALIZATION.md "Fonts").

Vendored rather than fetched: CI builds fetch through mirrors of each
dependency, and this one is small enough to keep in the tree.
