#pragma once

namespace kke {

// Files that arrive after the game started. A web export fetches its big
// fonts (CJK, emoji) while the game runs instead of before it starts
// (tools/packaging/web_export.py, docs/WEB.md "Download size"): this number
// goes up each time a batch has landed in the file system, and whoever
// skipped a missing file at start (UiModule's fonts) tries it again then.
// Always 0 outside a browser. Call it from the main thread.
unsigned lateFilesArrived();

} // namespace kke
