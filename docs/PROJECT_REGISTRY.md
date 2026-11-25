# The project registry: the hidden `.kke/` folder

Every project keeps a small hidden folder, `.kke/`, for the engine, the editor and AI helpers.
**Git stays the real backup.** `.kke/` is what lets a tool say what a project is, what changed
and whether it is healthy, even in a folder that is not under git. Everything in it can be
deleted; the engine writes it again.

Status: **[theory]** until the build PC has run `tests/test_ids.cpp` (Registry, History and
Health tests) and the mouse tests have driven the menu entry.

| File | What | Commit it? |
|---|---|---|
| `.kke/project.json` | the project's own UUID, its name, the engine that made it, when | yes |
| `.kke/history.jsonl` | one JSON object per line: what happened and when | yes |
| `.kke/health.json`, `health.md` | the last Project Analyzer report | no |
| `.kke/snapshots/` | copies of small text files, for time travel | no |
| `.kke/.gitignore` | keeps the two "no" rows out of git | yes |

## The Project Analyzer

Asks "is this project in good shape?" in plain words.

- Editor: **File > Analyze Project**. Problems go to the Problems panel, the report opens in the
  Code tab.
- Terminal: `./kke analyze <project>` (a project name, or any folder). `--fix` gives assets and
  the project their ids; without it nothing is written except the report in `.kke/` (only when the
  project already has a `.kke/`). `--no-unused` leaves out the "nothing uses this" list.
- MCP: the same tool, `analyze`. Exit code 0 means no errors and no warnings.

| Code | Meaning |
|---|---|
| H001 / H002 | no `game.json` / `game.json` does not parse |
| H010 | two files shared one asset id (a copy made outside the engine); the copy got a new one |
| H011 | assets with no id yet |
| H012 / H013 / H014 | a `.meta` of a file that is gone / a damaged `.meta` replaced / a `.meta` that cannot be written |
| H020 | a data file (JSON, YAML, level, scene, `editor_placed.json`) does not parse |
| H021 | a level problem: leak, no player start, a start inside a wall ... |
| H030 | a script names a file (`"models/axe.glb"`) that is not in the project |
| H031 | a script reaches outside the project (an absolute path or `..`) |
| H040 | an asset nothing in the project mentions (information, never a failure) |
| H050 | the project has no id yet |

## History and time travel

`history.jsonl` records: `assets.scanned`, `asset.moved`, `placed.saved`, `level.saved`,
`health.checked`, `point.taken`, `point.restored`, `file.restored`. Saving the scene
(`editor_placed.json`) or a level keeps a copy of the file as it was before and as saved.

Time travel is **best effort and text only** (Lua, JSON, YAML, UI, Markdown, `.meta`; up to 2 MB
each). Models, pictures and sounds are not copied: use git for those.

```
./kke history <project>                          the last events
./kke history <project> --versions scripts/editor_placed.json
./kke history <project> --restore-file scripts/editor_placed.json --at 2026-11-25T00:12:03Z
./kke history <project> --point "before the big change"    keep every text file now
./kke history <project> --points                           the kept points
./kke history <project> --diff 20261125T001203Z            what restoring would change
./kke history <project> --restore 20261125T001203Z         put changed and missing files back
```

Restoring keeps the file as it is now first, so a restore can be undone. Files made since a
point are never deleted.

## Code

`kke/ProjectRegistry.h` (project id), `kke/ProjectHistory.h` (events, snapshots, points),
`kke/ProjectHealth.h` (the analyzer), `tools/registry/main.cpp` (`kke_registry`, what `./kke`
runs), `tools/agent/kke_agent.py` (`analyze`, `ids`, `history`). The engine's name is in one
place: `kke/EngineName.h`.

## Not done yet

- A Project Analyzer panel with fix buttons (today: Problems rows and the Markdown report).
- History events for every editor edit (today: saves, asset moves, scans, health runs).
- The launcher does not show a project's health yet.
