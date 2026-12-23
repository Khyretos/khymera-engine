| `kits/` | The starter kits New project starts from ([Projects](manual/projects.md)), one folder per kit with its `kit.json`. Change one or add your own. | Never: new kits are added, yours are kept. |
# Installing Khymera Engine (task 158-40j)

An installed Khymera Engine is one folder (still named after Kreative Kompas,
so an update lands where the earlier version is: [BRANDING.md](BRANDING.md)). Everything in it has its own
place, so you, and the AI assistant, can always see what is where and
change what is yours.

```
Kreative Kompas/
  khy, khy.cmd           start here: ./khy editor (Linux), khy editor (Windows)
  bin/                   the programs: the editor, example games, demos, tools, runtime/
  games/                 your games, the starter template and the example games
  demos/                 one project per engine feature (if you chose them)
  kits/                  the starter kits New project starts from (Blank, 3D base, 2D base, ...)
  docs/                  the manual: index.html opens it offline
  skills/                what the AI assistant knows how to do: yours to change
  config/assistant.yaml  which AI models the assistant talks to
  tools/                 the agent tools the assistant and ./khy use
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
| `tools/` | The engine's agent tools (`./khy docs`, `./khy run`, the MCP server) and the assistant. | Yes. |
| `AGENT-RULES.md` | What agents may and may not do here, in plain words. The rules are in the assistant's own code. | Yes. |

## The installer

Download Khymera Engine and start it:

- **Linux:** double-click the `.AppImage` (or run it). The first time, it
  opens the installer. Later it opens the installed editor;
  `--install` opens the installer again, to update or to install in
  another folder.
- **Windows:** double-click `kreative-kompas-<version>-setup.exe`. From the
  `.zip`, double-click `Install Khymera Engine.cmd` instead.

The installer is one screen in the editor's own look:

![The installer screen](images/installer.png)

1. **Where it goes.** The folder, with **Browse** (your system's folder
   dialog) and **Default** (Linux `~/.local/share/kreative-kompas`,
   Windows `%LOCALAPPDATA%\Programs\Kreative Kompas`). No administrator
   rights are needed. If Khymera Engine is in that folder already, it
   says so, and **Install** becomes **Update**. A folder with other files
   in it is never written over: Khymera Engine goes in a new
   `Kreative Kompas` folder inside it, and the screen shows that path
   before you press Install.
2. **What to install.** The offline manual, the feature demos, and a menu
   entry (Linux applications menu, Windows Start menu), each on or off.
3. **What goes where.** The table above, with a lock on the parts an
   update keeps as you left them.
4. **Install.** Each step is shown as it runs, with a bar for the files.
   At the end, **Open the editor** starts it on your projects, **Show the
   folder** opens it in your file manager.

The idea of one calm screen that says where things go and what is
happening comes from the Longshot launcher (longshot.magicbean.dev,
GPL-3.0-or-later). Only the idea: no code or art is taken.

Behind the screen: `engine/src/Installer.cpp` copies the running
program's folder (`bin/`) and its payload (`bin/install/`, which
`install_layout.py --payload` writes; `package.sh` does it for every
download) into the folder. `KHY_INSTALLER=1` asks the editor for the
installer screen; `KHY_INSTALL_PAYLOAD` points it at another payload.
The installer is itself a running engine program, so what a program writes
for whoever ran it (its log in `logs/`, saves, settings, the window layout,
`session.lock`, [Safe start](SAFE_START.md)) is never copied out of the
programs' folder, and a file gone between the list and its copy is skipped rather
than stopping the install half done.
The Windows setup .exe is `tools/packaging/windows_setup.nsi` (NSIS, zlib
licence): it only carries the files and starts the same screen.

## Using a download without installing it

A download that is only unpacked works too: `./khy editor`, `./khy new
my_game` and the rest use the `install/` folder beside the programs. A new
game goes in its `install/games/`, where the editor lists it, and
installing from that folder takes the game along.

## Making games in an install

An install has no C++ compiler, so a new game (the **+** on the Projects
page, or `./khy new my_game`) is the starter template's Lua, art and
docs, run by the starter game's program (`"host": "starter_game"` in its
`game.json`). Everything a game's level, rules, controls and UI need is
Lua ([Scripting](SCRIPTING.md)). New C++ modules need the engine's source
folder ([Building](BUILDING.md)).

## Making the install folder

    python3 tools/packaging/install_layout.py build/bin "OUT" [--no-manual] [--no-demos]

writes the folder above from a build. Run it again over an install to
update it; a folder with other files in it is refused. The installer runs
the same steps behind its screen.

Tests: `tools/packaging/test_install_layout.py`.
