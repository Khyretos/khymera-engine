# Starter kits

What a new project starts with (Kees 2026-11-24: "the editor itself should be able to start blank"). The launcher's
**New project** offers them, and **File > Import Starter Kit...** adds one to a project later. A project starts
**Blank** unless you pick another kit.

| Kit | What it adds |
|---|---|
| `blank` | Nothing: an empty scene, a `scripts/main.lua` to start writing in. No character, no level, no asset packs. |
| `3d_base` | The starter game, with the character's model and animations copied into the project's `assets/animations/`: the animated character (WASD, mouse, jump, sprint, vault, climb) and the small world with stairs, walls to hang from and crates. |
| `2d_base` | A 2D side view: a tile level, a hero who walks and jumps (A/D, Space), a 2D camera. Nothing 3D runs. |

Each kit is a folder: `kit.json` says what it is and which files it copies (`include`, from the kit's folder, and
`from` + `files`, from elsewhere in the engine, and `copy`, files of the engine's `assets/` folder kept at the same place), and its `game.json` is merged into the project's: `modules` and
`packs` are joined. A 3D kit (one with the player, bodies or models) is refused in a 2D game, before anything is copied: a 2D game runs no 3D, so its scripts could not work there. Files the project already
has are never overwritten.

**Your own kits.** **File > Export as Starter Kit** saves the open project as a kit in your own kits folder (the user
data folder's `kits/`, `~/.local/share/KreativeKompas/kits/` on Linux, or the folder `KKE_USER_KITS` names). It is the
same shape as these: a `kit.json` whose `include` lists every file of the project (not `game.json`, `README.md`, hidden
folders or build outputs) and a `game.json` with the project's `modules`, `packs`, `tags` and `mood`. New project lists
your kits after the engine's; a kit of yours never takes the name of one of the engine's (projects::exportKit).
