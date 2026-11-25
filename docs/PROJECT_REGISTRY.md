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
| H030 | a script, data file or UI file names a file (`"models/axe.glb"`) that is not in the project |
| H031 | it reaches outside the project (an absolute path or `..`) (R7) |
| H032 | a link (symlink) inside the project leads outside it (R7) |
| H033 | game.json names a place outside the project (R7) |
| H040 | an asset nothing in the project mentions (information, never a failure; animation libraries under assets/animations/ are not listed) |
| H050 | the project has no id yet |
| H051 | the folder is the program's own files (build tree or download): Fix ids and the history write nothing there |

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
./kke history <project> --lost scripts/editor_placed.json  things the file had and has no more
./kke history <project> --restore-part scripts/editor_placed.json --pointer /added/Crate_1   bring one back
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

## The panels

- **View > Project Health** lists the analyzer's findings (errors first), a filter, **Check again** (reads only),
  **Fix ids** and **Open report**. Click a row to open the file on its line (the Code tab).
- **View > History** shows the versions kept of the open file (each save keeps one), **Keep a version now**, and
  **Restore** per version. A restore is one undo step (Edit > Undo writes the newer text back) and the text the file
  had is kept first. The panel says that git stays the real backup: `.kke/snapshots/` is not committed.
- The History panel also has **Things this file lost** (a placed model or light the JSON file had in a kept version:
- **Things this file changed** lists what the file still has but had differently in a kept version (a model that was moved): **Put back as it was** puts just that thing back (its place and settings), the rest stays, and Edit > Undo changes it again. In the version table the whole row is a pick area, but its Restore button takes its own click.
  **Bring back** puts just that one thing back, one undo step) and **Restore points** (**Save a restore point** keeps every
  text file; **Put the project back** restores the files that changed or went missing, one undo step for all of them;
  files made since stay).
- For pictures and tests: `KKE_EDITOR_RUN=health.open=H030` (what a click on the first H030 does),
  `history.file=scripts/a.lua`, `history.restore=0` (0 is the newest kept version), `history.point=name`,
  `history.restorepoint=0` (0 is the newest point), `history.bringback=0` (the first thing the picked file lost), `health.fixids` (the Fix ids button: one undo step).
- `kke_registry keep <project> <file> [why]` keeps a version from a terminal.

## Not done yet

- Per-finding fix buttons in the Project Health panel (today: one **Fix ids** button for H010-H014/H050 and a row click that opens the file).
- Editing a restored file that is open in the Code tab with unsaved edits: the Code tab says the file changed on disk and asks Reload or Keep; Restore does not close it.
- History events for every editor edit (today: saves, asset moves, scans, health runs).
- The launcher does not show a project's health yet.

## Never in the program's files

`.kke/` (registry, history, snapshots, health report) and `.meta` files are only made in a project folder of your own. A game folder inside the build tree or the download (what `programsRoot()` finds) is shared by everyone who runs that game, so `ensureInfo`, `keep`, `logEvent`, `takePoint` and Fix ids refuse it (`insideProgramFiles`); to edit a shipped game, copy it to your own folder first. The test `ProjectRegistry.NothingIsWrittenIntoTheProgramsOwnFiles` fails if that changes.
