# Decisions

- 2026-11-24: assets of this project stay local (the repo ignores `games/*/assets/**`); `MANIFEST.md` lists them and
  Lesson 2 teaches importing them. Kenney's packs are CC0, credited in README and manifest, row in docs/DEPENDENCIES.md.
- 2026-11-24: the project is a folder first; level and rules come from the editor run, not from hand-written Lua.
- 2026-11-24: no game.json yet: it comes from the editor's New game (it also adds main.cpp and CMake). Draft kept out of the repo so check_game_modules stays green.
