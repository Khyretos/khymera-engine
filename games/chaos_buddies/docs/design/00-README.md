# Chaos Buddies: design docs (draft 1, 2026-11-21)

Status: DESIGN ONLY (draft 2, Kees's answers folded in, see 08). No engine code. The build starts after the editor fixes and the per-project structure work (Kees 2026-11-21).

These files are written to move into the repo as `games/chaos_buddies/docs/` once the editor thread's project layout exists. Until then they live here.

| File | What it holds |
|---|---|
| 01-team-buddies-study.md | What the 2000 game was: loop, mechanics, modes. What we keep, change, drop. |
| 02-core-loop-and-rules.md | Chaos Buddies pitch, core loop, demolition win, spawn protection, modes, local and online play. |
| 03-maps-and-bases.md | Map sizes, biomes, generation steps, base layout, spawn structures, tunnels. |
| 04-crates-pad-units.md | Crates, carrying, wagon, build pad, computer menu, unit crafting. |
| 05-weapons-damage-vehicles.md | Damage classes and matrix, slaps and ragdolls, vehicles by map size, demolition measurement. |
| 06-engine-mapping-and-gaps.md | Each feature mapped to an existing engine system, with the gaps. |
| 07-feedback-questions-milestones.md | Honest design feedback, open questions, proposed milestones. |
| 09-match-settings-and-materials.md | Match settings (base material, time limit, win %), shared engine materials (task 220), custom bases later. |
| 10-visual-design.md | The game at a glance with pictures: core loop, maps now and next, teams, the shop, what is built (2026-12-08). |
| 08-decisions-log.md | Kees's answers (2026-11-21 16:37 UTC) and what changed in these docs because of them. |

Rules for this game (from the project rules): learn from Team Buddies, reimplement, never copy names, characters or art. FOSS by default, modular, 60+ fps, every effect tunable, strict warnings 0, motion needs video, visual work needs Kees's look-OK. Every number in these docs is a starting guess and goes into a data table, not into code.

Sources used: the three saved pages in Learning/Team buddies (Wikipedia, Giant Bomb, Grokipedia), Kees's message of 2026-11-21 15:55 UTC, and research/weekend-ideas-2026-11-21.md (block siege note, Kreative Kodoku note).
