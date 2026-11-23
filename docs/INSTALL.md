# Installing Kreative Kompas (task 158-40j)

An installed Kreative Kompas is one folder. Everything in it has its own
place, so you, and the AI assistant, can always see what is where and
change what is yours.

```
Kreative Kompas/
  kke, kke.cmd           start here: ./kke editor (Linux), kke editor (Windows)
  bin/                   the programs: the editor, example games, demos, tools, runtime/
  games/                 your games, the starter template and the example games
  demos/                 one project per engine feature (if you chose them)
  docs/                  the manual: index.html opens it offline
  skills/                what the AI assistant knows how to do: yours to change
  config/assistant.yaml  which AI models the assistant talks to
  tools/                 the agent tools the assistant and ./kke use
  AGENT-RULES.md         what the assistant may and may not do
  README.md              this map
```

| Folder or file | What it is for | Replaced on update? |
|---|---|---|
| `bin/` | The programs and what they read (`runtime/`: shaders, fonts, the offline manual). | Yes, as a whole. |
| `games/` | Your games. Each is a folder with `scripts/`, `assets/` and `game.json` ([Projects](manual/projects.md)). | Never: new example games are added, yours are kept. |
| `demos/` | The feature demos as projects, to learn from and copy. | New ones added. |
| `docs/` | The manual, in Markdown, and `index.html`, which opens the offline manual. The editor opens it with Help > Manual (Shift+F1). | Yes. |
| `skills/` | Agent skills, one folder per job with a `SKILL.md` ([The AI assistant](ASSISTANT.md#skills)). Change one to change how the assistant works; add one to teach it. | Never: yours are kept. |
| `config/assistant.yaml` | The assistant's models, speech server, MCP servers and rules ([The AI assistant](ASSISTANT.md)). | Never. |
| `tools/` | The engine's agent tools (`./kke docs`, `./kke run`, the MCP server) and the assistant. | Yes. |
| `AGENT-RULES.md` | What agents may and may not do here, in plain words. The rules are in the assistant's own code. | Yes. |

## Making games in an install

An install has no C++ compiler, so a new game (the **+** on the Projects
page, or `./kke new my_game`) is the starter template's Lua, art and
docs, run by the starter game's program (`"host": "starter_game"` in its
`game.json`). Everything a game's level, rules, controls and UI need is
Lua ([Scripting](SCRIPTING.md)). New C++ modules need the engine's source
folder ([Building](BUILDING.md)).

## Making the install folder

    python3 tools/packaging/install_layout.py build/bin "OUT" [--no-manual] [--no-demos]

writes the folder above from a build. Run it again over an install to
update it. The installer (next) runs the same steps behind its screen.

Tests: `tools/packaging/test_install_layout.py`.
