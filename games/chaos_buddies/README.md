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

Made from the starter template; how the template's player, camera and scripts work: [games/template/README.md](../template/README.md).
