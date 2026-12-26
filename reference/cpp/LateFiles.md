# khy/LateFiles.h

Files that arrive after the game started. A web export fetches its big fonts (CJK, emoji) while the game runs instead of before it starts (tools/packaging/web_export.py, docs/WEB.md "Download size"): this number goes up each time a batch has landed in the file system, and whoever skipped a missing file at start (UiModule's fonts) tries it again then. Always 0 outside a browser. Call it from the main thread.

- `unsigned lateFilesArrived()`: Files that arrive after the game started. A web export fetches its big fonts (CJK, emoji) while the game runs instead of before it starts (tools/packaging/web_export.py, docs/WEB.md "Download size"): this number goes up each time a batch has landed in the file system, and whoever skipped a missing file at start (UiModule's fonts) tries it again then. Always 0 outside a browser. Call it from the main thread.
- `bool lateFilesPending()`: True while a web export is still fetching some: a file that is missing then may only be on its way, so it is no problem to warn about yet. Always false outside a browser. Call it from the main thread.
