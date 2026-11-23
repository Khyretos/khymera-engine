# Chaos Buddies: the idea

A goofy base-destruction party game in the spirit of Team Buddies (PS1, 2000): learned from, never copied (no names, characters or art).
Teams fetch parachuted crates, stack them on their build pad, order tools, guns and explosives at a computer,
and tear down the enemy base. The base walls are the health bar: lose 90% of them and you lose.
Nobody dies to explosions; they get thrown. The fun is physics: walls in chunks, people flying, crates stolen at the last second.

- The full spec (MVP, rules, items, controls, files): [docs/SPEC.md](docs/SPEC.md)
- Every decision and why: [docs/DECISIONS.md](docs/DECISIONS.md)
- Every asset, its pack and where it is used: [docs/ASSETS.md](docs/ASSETS.md)
- The design study with Kees's answers: [docs/design/](docs/design/)
- The work list: [TASKS.md](TASKS.md)

## Make a game like this

Change `data/match.json` (base material, win %, time limit) to get a different game without code.
The rules are Lua in `scripts/`; each file is one part of the game (SPEC.md section 6).
