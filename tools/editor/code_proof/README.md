# Code tab proof files

Files with a mistake in each, for pictures and checks of the editor's Code tab
(docs/EDITOR.md "Code tab"). `tools/editor/code_shots.sh` opens them in the editor
and takes the pictures. Do not fix the mistakes: they are the point.

| File | The mistake | Found by |
|---|---|---|
| enemy.lua | `physics.boxx` (typo), `player` (unknown), a `while true` with no way out | lua-check |
| level.json | a comma before `}` | json |
| hud.rml | `</div>` closes the open `<span>` | markup |
| hud.rcss | `#score {` never closed | rcss |
| settings.yaml | a tab in the indent | yaml |
| Player.cpp | `p.jum()`, `missingCounter` | clangd (when installed; `compile_flags.txt` gives it the engine headers) |
