# Questions that are answered here

The short answers. Each one points to the page that has the whole answer.

**How do I start a game?** `tools/new_game my_game`, then `tools/check_game my_game`. [Projects](projects.md).

**Where does my code go?** Lua in `scripts/` (reloads on save). C++ only when Lua cannot do it: a module of your own,
listed in `main.cpp`. [Anatomy of a demo](demo-anatomy.md).

**Which function do I call?** Search the [Lua API](../reference/lua-api.md) or the [C++ headers](reference/cpp-api.md);
the search box at the top of the side bar (press `/`) searches all of them, and the [function index](../reference/functions.md) lists every one.

**Is there an example of this function?** Every Lua function lists the cookbook recipes and game scripts that call it
(`engine/api/khy_examples.json`, [EXAMPLES.md](../EXAMPLES.md)).

**I want to make a ___ game.** [Make this kind of game](make/index.md).

**Can I include SDL / Jolt / RmlUi / ImGui in my game?** No. Use the `khy::` API. If something is missing, that is a gap
in the engine API: add it there. [Layers](layers.md).

**How do I read the keyboard, mouse, pad or touch?** `Module::onInput(const khy::InputEvent&)`, or rebindable actions
through `InputModule`. [The engine API](new-apis.md), [INPUT.md](../INPUT.md).

**How do I make a menu or HUD?** An `.rml` file and a `khy::ui::Page`. [The engine API](new-apis.md),
[`rmlui_demo`](make/rmlui_demo.md).

**How do I add a sound?** [AUDIO.md](../AUDIO.md), [cookbook: sound](../cookbook/audio.md). Use real recorded sounds where
there are some; materials make impact sounds.

**Where do the models come from?** Packs on your disk (`KHY_ASSETS_DIR`), found by name. Paid packs are never in git.
[ASSETS.md](../ASSETS.md), [Projects](projects.md).

**How do I make a character move well?** [Procedural animation map](animation.md).

**How do I make it multiplayer?** [NETWORKING.md](../NETWORKING.md), [LOBBY.md](../LOBBY.md); rollback netcode for fighting
games: [`rollback_fight`](make/rollback_fight.md); a server with no window: [SERVER_HOSTING.md](../SERVER_HOSTING.md).

**It is slow.** [PROFILING.md](../PROFILING.md), [OPTIMIZATION.md](../OPTIMIZATION.md), [BENCHMARKS.md](../BENCHMARKS.md).
Performance is a goal: 60 fps or more on a toaster; every effect has a tunable.

**It crashes or logs a warning.** Warnings are errors here. `tools/check_game` prints them with file and line.
[skills/check-and-debug](../skills/check-and-debug/SKILL.md), [CRASH_REPORTS.md](../CRASH_REPORTS.md).

**Why does it look or feel like that?** The [lessons](../lessons/index.md) hold every decision with the settings that worked.

**How do I let an AI work on this?** [Agents, CLI and MCP](agents.md), [AI_ASSISTANTS.md](../AI_ASSISTANTS.md).

**How do I use the editor?** [The editor](editor.md).

**What runs on which platform?** [PLATFORMS.md](../PLATFORMS.md).

**What is allowed (licences)?** [DEPENDENCIES.md](../DEPENDENCIES.md); the engine is MIT; art packs keep their own licence.

**How do I contribute a fix?** [CONTRIBUTING.md](../CONTRIBUTING.md); every fix adds a lesson ([lessons](../lessons/index.md)).
