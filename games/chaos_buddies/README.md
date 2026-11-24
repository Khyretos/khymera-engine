# Chaos Buddies

A goofy base-destruction party game (task 225). **Status: project set up and spec written; the playable slice starts after Kees answers the questions in [docs/SPEC.md](docs/SPEC.md) section 8.** Until then it runs as the starter template.

| Read | For |
|---|---|
| [IDEA.md](IDEA.md) | The idea in one paragraph |
| [docs/SPEC.md](docs/SPEC.md) | The MVP, rules, items, controls, how it is built, open questions |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Every decision and why |
| [docs/ASSETS.md](docs/ASSETS.md) | Every model and sound, its pack and where it is used |
| [TASKS.md](TASKS.md) | Small tasks with a check each |
| [data/](data/) | match.json, items.json, crates.json: every number in the game |
| [docs/design/](docs/design/) | The design study 00-09 with Kees's answers |

## Run it

```sh
./kke game chaos_buddies          # from the play folder
cd build/bin && ./games/chaos_buddies
```

Switches for test runs and filmed proof (each is `KKE_OPTION_<NAME>=value` before the command):

| Switch | What it does |
|---|---|
| `RIVAL=0` | No AI rival |
| `FILL_PAD=5` | Five crates on each pad at the start |
| `LEVEL=name` | Plays `levels/<name>.level.json` instead of the arena |
| `VIEW=first`, `PITCH=-80` | Starts in first person, looking down |
| `PROOF=chase` | The camera follows the rival from behind its shoulder, the way a player sees it (for videos) |

A filmed run: `KKE_MAIN_MENU=0 KKE_OPTION_PROOF=chase KKE_OPTION_FILL_PAD=5 KKE_FIXED_DT=60 KKE_SHOTS=... ./games/chaos_buddies`.

Made from the starter template; how the template's player, camera and scripts work: [games/template/README.md](../template/README.md).
