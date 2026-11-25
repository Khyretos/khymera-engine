# Showcase page

`showcase/index.html` is the page Kees opens to see what the engine can do: every task from TASKS.md
with its videos, pictures and numbers, and a **Recent work** tab with the latest green batches, newest
first, each picture with its proof tag ([proven] / [theory] / [refactor]) and whether it came from the
real GPU or the cloud's software renderer.

Who does what:

- The list thread keeps `status/recent-work.json` in the project files after every green batch and
  packs its pictures as `status/recent-media.tar.pNN` (under 10 MB each) with `recent-media.sha256`.
- The build thread, after every green batch, fetches `TASKS.md`, `status/recent-work.json` and the
  `recent-media` parts into one folder and runs `tools/showcase/update.sh <that folder>`.

Files: `build_showcase.py` (the task pages, reads TASKS.md and every video and picture under
`showcase/`), `showcase-template.html`, `recent.py` (the Recent work tab), `update.sh` (both steps).
