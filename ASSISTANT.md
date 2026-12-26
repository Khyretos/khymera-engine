# The AI assistant in the editor (task 227c)

A chat with **your own AI model** at the editor's lower right, under the
Inspector (its own place: picking something never covers it). You say what you want ("add a jump pad near the start",
"where is the graph viewer?", "what is my game missing?") by typing or by
speaking. It answers, and it does the work:

- it looks things up in the manual before it guesses;
- it reads and changes the game's scripts, data and UI files;
- it runs the game to check for errors and takes pictures;
- it works in the open editor: opens panels, picks things in the scene,
  runs Lua in the running game.

It only does game work. It can change files in the project's folder, and
it never changes the engine.

It is open by default. Closed, **View > AI Assistant** (Ctrl+Alt+I) or
"assistant" in the search box (Ctrl+P) brings it back. Drag its tab to put
it anywhere in the editor. The **Dock** button (the last one on the row)
puts it under the Inspector again, or in a column of its own on the right
or left, or pops it out: **Pop out in its own window** opens the chat in a window of its own, to put on another screen: it
keeps the conversation and still works on this editor (over its live
link; Show me points in the editor's window). Close that window, or press
**Bring it back here**, and the chat is in the editor again. The helper
starts in the background, so the editor never waits for it.

## Set it up once

New to this? Three step-by-step guides, in the manual: [connect a hosted AI with an API key (easy)](setup/assistant-frontier.md),
[advanced: a model and speech on your own computer](setup/assistant-local.md) and [advanced: the engine MCP server](setup/assistant-mcp.md)
(the assistant works better when it is available). The panel's **Test connection** button (the plug) says what works and what does not.

The assistant talks to any model you run yourself:

- **Ollama** on this PC (no set-up beyond `ollama pull <model>`);
- any **OpenAI-compatible server**: llama.cpp's server, vLLM, LM Studio,
  LocalAI, or Ollama on another machine;
- **Claude** (`provider: anthropic`) or **OpenAI** (`provider: openai`,
  `apiBase: https://api.openai.com/v1`), with your own API key.

It is set up in **one file**, the way Continue (continue.dev, Apache-2.0)
sets up its models in its `config.yaml`
(<https://docs.continue.dev/reference>): a list of models with a provider,
an address and a key, plus MCP servers. Khymera adds two things to that
shape: a speech server, and a request budget.

1. Copy `tools/agent/assistant.example.yaml` to `~/.config/khy/assistant.yaml`.
2. Fill in your model.
3. Press the **reload** button in the panel.

Without your own file, the panel uses the example: Ollama on this PC with
`qwen3.5:9b-q8_0`.

The config is looked up in this order, and the first one found is used:

1. the file named by `KHY_ASSISTANT_CONFIG`;
2. `~/.config/khy/assistant.yaml` (or `.json`);
3. `config/assistant.yaml` (or `.json`) in an installed engine's folder;
4. the example.

The **gear** button in the panel opens the file in use in the Code view.

A project may bring its own `<project>/assistant.yaml` (or `.json`). It is
used on top of yours, unless `KHY_ASSISTANT_CONFIG` names a file. Whoever
made the project wrote it, so it may only:

- add `rules`;
- put models first in the list: `models` with the `name` of one of yours,
  or a model of the Ollama on this computer (`provider: ollama`, its
  `name`, `model` and sizes).

Everything else in it is ignored: `mcpServers`, `buildCommand`, `speech`,
`confirm`, spending and step limits, and any address or key. A project you
download can't start a program, choose a server or use your key. When
something was left out, the panel shows a pill marked **!** that says what.
Put those settings in your own file instead.

```yaml
models:
  - name: Qwen on my server         # shown in the panel's Model list
    provider: openai                # openai (any OpenAI-compatible server) or ollama
    model: qwen3.5:9b-q8_0          # the model's name on that server
    apiBase: http://your-server/v1  # the server's OpenAI-compatible address (ollama: leave out for this PC)
    apiKeyFile: ~/.config/khy/model.key   # the key, read from this file, never shown or saved elsewhere
    roles: [chat]
    requestBudgetKB: 100            # the most one request may hold (see "Small models")
    temperature: 0.2
speech:
  - name: Whisper on my server
    provider: openai
    model: whisper-1
    apiBase: http://your-server/v1
    apiKeyFile: ~/.config/khy/speech.key
    language: en
mcpServers:
  - name: Blender
    command: uvx
    args: [blender-mcp]
rules:
  - Keep answers short.
```

| Field | What it does |
|---|---|
| `models[]` | The models you can pick in the panel. The first `chat` model is the default. |
| `provider` | `openai`: any server that speaks OpenAI's `/chat/completions` with tools, OpenAI's own included. `ollama`: Ollama, through its OpenAI-compatible address (`/v1` is added). `anthropic`: Claude, through Anthropic's Messages API (`https://api.anthropic.com/v1` unless `apiBase` says otherwise); when a safety check declines a request, the API answers it with another Claude model (`fallbacks: off` turns that off). |
| `apiBase` | The server's address, ending where `/chat/completions` follows (`.../v1`, or `.../v3` if your server serves that). |
| `apiKeyFile`, `apiKeyEnv`, `apiKey` | The key: from an environment variable (`apiKeyEnv: ANTHROPIC_API_KEY`), read from a file (the key alone, or a note with a line `key: ...`), or written in the config. With both `apiKeyEnv` and `apiKeyFile`, the variable wins when it is set and the file is the fallback. Ollama needs none. The key is sent as `Authorization: Bearer <key>` and never printed. |
| `apiBaseFile` | Instead of `apiBase`: a note on this machine holding the address (the first `http...` in it is used), so the address never goes in a project or the repository. |
| `requestBudgetKB` | The most one request may hold, in KB, with the tool list. The oldest turns are dropped first, always whole. The default is 100. |
| `contextTokens` | The model's context in tokens. The budget follows it (about 3 bytes a token, a quarter left for the answer): 90000 gives about 200 KB. With `requestBudgetKB` too, the smaller wins. |
| `effort` | Claude only: how hard it thinks before it answers, `low`, `medium`, `high`, `xhigh` or `max` (Anthropic's `output_config.effort`). More is better on hard work and spends more tokens; left out, Claude Opus 5.5 uses `medium`. The example lists Claude three times (high, max, low) so the panel's model list doubles as the effort picker. |
| `maxTokens`, `temperature`, `timeout` | Passed to the model; `timeout` is in seconds (300 by default). |
| `speech[]` | A speech-to-text server with OpenAI's `/audio/transcriptions`: faster-whisper-server, speaches, or whisper.cpp's server. Without one, the microphone button is off. |
| `mcpServers[]` | More tools. `command` + `args`: a server the assistant starts on demand (stdio), such as Blender's. `url` or `urlFile`: a server on the network (MCP streamable HTTP, with an optional key like a model's). The engine's own tools are always there and run on this machine, fenced to the project, so a remote engine MCP's tools of the same names are left out. |
| `rules[]` | Your standing instructions, added to every conversation. |
| `confirm` | When it asks you first: `ask` (the default: before replacing a whole file, deleting a key or making a new game), `always` (before every change), `never`. |

## Using it

- **Is it connected?** Under the model's name a line says **Connected**
  (green) or **Not connected** (red) for the model you picked. Without a
  model server, a **Set up the AI assistant** card says what is wrong and
  the three steps: start a model server, copy the example config, press
  **Retry**. **AI setup guide** opens this page; **Open the config** opens
  the config in the Code view. The panel never shows the server's address.
- **Typing:** write in the box at the bottom. **Enter** sends, and
  Ctrl+Enter starts a new line.
- **Speaking:** press the **microphone**, talk, and press it again. The
  recording goes to your speech server, and "You (spoken)" shows what it
  heard before the answer.
- **While it works:** each tool it uses shows as a grey line, such as
  `docs: words=jump pad`. A tick or a cross under it says whether the
  tool worked, and hovering shows the tool's answer. **Stop** ends a turn.
- **New conversation:** the **+** button starts one. The old conversation
  is kept next to it (see "The conversation").
- **Earlier conversations:** the clock button lists the kept ones (when,
  the first words, how many messages). Click one to carry it on; the open
  one is kept in its place. **Delete old conversations** (pressed twice)
  deletes the kept ones; the open one stays. The circle at the end of the
  pills shows how full the model's context is.
- **Tryouts:** an empty chat offers a few questions to try.
- **Making things you can see:** "add a spinning cube" adds a cube in the
  middle of the view (`add`) and gives it the **Spin** component
  (`component`), the same as **+ Add** and **+ Add component** do. Each is
  one editor step: Ctrl+Z takes the spin off, and Ctrl+Z again takes the
  cube away. Press **Play** to see it turn.
- **Showing you where:** when you should click or fill in something, the
  assistant points at it: a glowing orange frame, an arrow and a short note
  next to the control. Click the control (or the note), or press Escape, and
  it goes away. The chat keeps a **Show me** button for each, to see it again.

## What keeps it safe

The assistant can do only what these rules allow. They are in its code
(`Guard` in `tools/agent/khy_assistant.py`), not only in its instructions,
so a model can't talk its way past them.

| It can | It can't |
|---|---|
| read the manual, the lessons, the engine's code and every project | read files outside the engine folder |
| change files inside the **open project's folder**; with your yes for each file, the engine's and the game's program's C++ and shaders, and in the engine's source folder its tests (`tests/`) and manual pages (`docs/`, `.md` in `engine/`) | change generated files (`engine/api/`, `docs/api/`), another project, build files, its own config (`assistant.yaml`) or its `.khy/` folder |
| run and picture the game, run Lua in the running game (the game's sandboxed Lua: no files, no programs) | run a shell or any program other than the engine's own tools and the MCP servers you list |
| save a picture in the open project (with your yes when one with that name is there, and Undo) or in the build's `agent/` folder | save a picture or a run's output file anywhere else |
| open panels and pick things in the open editor | close the editor or switch to another project |
| replace a whole file, delete a key or make a new game **once you say yes** | do those without asking (unless `confirm: never`) |

- **Allow or Refuse:** when it asks, the question shows above the text
  box with **Allow** and **Refuse**. Nothing happens until you answer;
  after 10 minutes it counts as no.
- **Undo:** before it changes a file, the file is copied to
  `<project>/.khy/assistant/undo/<time>/`. The **undo** button (the
  curved arrow) puts back every file its last turn changed and removes
  the files it made. Press it again for the turn before.
- **Your keys:** read from the key file or environment variable when a
  request goes out, never written to the project, the conversation or
  the log.

## Skills

A skill is one folder with a `SKILL.md`: a name and a one-line
description at the top, then the steps, rules and code for one kind of
job. The assistant sees every skill's name and line, and reads the whole
of the one that fits before it starts, so a small model gets only what
it needs. The shape is that of agent skills (Anthropic's Agent Skills,
<https://docs.claude.com/en/docs/agents-and-tools/agent-skills>), so the
same folders work in other agents too.

It looks in three places, and the first skill with a name wins:

1. `<project>/skills/<name>/SKILL.md`: this game's own;
2. `~/.config/khy/skills/<name>/SKILL.md`: yours, for every game;
3. `docs/skills/<name>/SKILL.md`: the engine's (make-a-game,
   lua-scripting, explain-khy, check-and-debug, cpp-module).

To change how the assistant does something, copy the engine's skill to
your own folder and edit it; to teach it something new, add a folder.

```markdown
---
name: boss-fight
description: Make a boss with phases, a health bar and a win screen.
---

# Make a boss fight
1. ...
```

## What it can use

The tools are the engine's own commands, the same ones as `./khy` and the
`khy` MCP server (docs/AGENT_TOOLS.md). For a small model, each tool is
described in one line.

| Tool | What it does |
|---|---|
| `skill` | Read a skill (see "Skills"). |
| `docs`, `lessons`, `find`, `read`, `files`, `assets`, `projects`, `project` | Look things up: the manual, past fixes, the code, the game's files, models and sounds. |
| `write`, `edit`, `append`, `set`, `get` | Change the game's files. Only inside the open project's folder: anything else is refused (see "What keeps it safe"). |
| `run`, `shot` | Run the game headless for a few seconds (errors, warnings, prints), and take a picture. |
| `new` | Make a new game from the starter game. |
| `live` | Work in the editor that is open: run an editor command (`view.timeline` opens the Timeline), list or pick scene objects, list the controls on screen, run Lua in the running game, take a picture, read the problems. |
| `point` | Show you the part it means: a button, field or menu row, a panel (its tab, or all of it as "Inspector panel") or a thing's row in the Scene tree (by its name). The glowing frame, arrow and note above. It opens the panel first when the part is not on screen. |
| your MCP servers' tools | Blender's, for instance: make a model and save it into the project's `assets/`. |

`live` needs the editor's live link. `./khy editor` and the Projects page
turn it on. An editor started some other way needs `KHY_LIVE=1`; without
it, the assistant does not offer `live` or `point`.

## A model and the engine MCP on your server

When the model runs on a server (an OpenAI-compatible address ending in
`/v3`, model `Coder`, a context of about 90,000 tokens) and its address
and key are in a note:

```yaml
models:
  - name: Coder on my server
    provider: openai
    model: Coder
    apiBaseFile: ~/.config/khy/model-endpoint.md
    apiKeyFile: ~/.config/khy/model-endpoint.md
    contextTokens: 90000
mcpServers:
  - name: Engine on my server
    urlFile: ~/.config/khy/khy-mcp.md
```

The editor runs the engine's tools itself, so the engine MCP on the
server adds only the tools the editor lacks. Other chat clients (Open
WebUI, LibreChat, Zed, Continue) use that MCP address for the engine's
tools. Keep the notes out of the repository.

## Small models

A 9B model with a 16k context works. Requests are kept small in three
ways:

- **One line per tool.** The tool list is about 4 KB.
- **Short tool answers.** One tool's answer is cut to 4,000 characters,
  with a note saying how much was cut.
- **A request budget.** When a request would pass `requestBudgetKB`,
  whole old turns are dropped first. The system message and your newest
  message always stay.

As a guide, a 16k context fits in about 60 KB. For a server that refuses
requests over a size, such as about 100 KB, set the budget under that
size.

## The conversation

Each project keeps its conversation in
`<project>/.khy/assistant/chat.json`, so it carries on after a restart.
All of it is kept. When it no longer fits one request (the model's `contextTokens`), the assistant first writes a
summary of the older part and sends that with the newest messages word for word, so nothing is silently forgotten.
**+** renames the old one to `chat-<time>.json`. From the command line:
`--chats` lists them as JSON, `--open-chat chat-<time>.json` carries one on and
`--clear-chats` deletes them (each with `--project`).

## From the command line

The panel runs one command per turn. You can run it too:

```bash
python3 tools/agent/khy_assistant.py --say "what is my game missing?" --project games/my_game
python3 tools/agent/khy_assistant.py --audio said.wav --project games/my_game
python3 tools/agent/khy_assistant.py --audio said.wav --transcribe-only       # only say what was heard, no turn
python3 tools/agent/khy_assistant.py --models      # the config's models
python3 tools/agent/khy_assistant.py --check       # one short question: is the model reachable?
python3 tools/agent/khy_assistant.py --undo --project games/my_game   # put back the last turn's changes
python3 tools/agent/khy_assistant.py --ping                             # is the model server up? (what the panel's status line shows)
```

The command prints one JSON line per event: `heard`, `tool`, `result`,
`ask`, `reply`, `error`, `done` (and `status` for `--ping`). In a terminal it asks its questions
there; `--yes` says yes to all of them.

- Tests: `tools/agent/test_khy_assistant.py`. They use a stand-in model
  server that asks for a tool and then answers.
- Without a model: `python3 tools/agent/standin_model.py --config OUT.json`
  serves a scripted stand-in and writes a config for it (start the editor
  with `KHY_ASSISTANT_CONFIG=OUT.json`). Ask it for "a spinning cube" and it
  adds one with the Spin component, the way a real model should.
- Pictures: `KHY_EDITOR_ASSISTANT=1` opens the panel, and
  `KHY_EDITOR_ASSISTANT_SAY=<words>` sends those words once.

## Where it ran into its limits (G134)

The assistant keeps every conversation in `<game>/.khy/assistant/chat*.json`. Read them for the places it could not
go on:

    python3 tools/agent/assistant_limits.py games/kreative_destruction games/chaos_buddies

It lists, most first, each tool the model asked for that does not exist, each rule that said no (a file outside the
project, another game, a missing yes), the answers cut to fit (`RESULT_CAP`, reads in parts), the turns that ran out of
steps (`maxSteps`), other failed tool calls, and the replies where it told you it could not do something, each with
the file and message number. Run it before and after a change to the assistant: the counts are the before and after
list. `--json` gives the same as JSON.

## Credits

- The config's shape: Continue (continue.dev), Apache-2.0, its
  `config.yaml` reference (<https://docs.continue.dev/reference>). We
  learned from it and wrote our own reader; no code was copied.
- The side panel: GitHub Copilot Chat in VS Code
  (<https://code.visualstudio.com/docs/copilot/chat/copilot-chat>).
- Tool calls: OpenAI's chat completions function calling, which Ollama,
  llama.cpp and vLLM serve too.
- Speech: OpenAI's `/audio/transcriptions`, as Whisper servers serve it.
- Tools: the Model Context Protocol (<https://modelcontextprotocol.io>),
  its stdio and streamable HTTP transports.
- Claude: Anthropic's Messages API with tool use
  (<https://platform.claude.com/docs/en/api/messages>).
- Skills: the SKILL.md shape of Anthropic's Agent Skills.

## Speech on the home server in one step

`python3 tools/agent/setup_speech.py` finds the note about Whisper on this machine, copies only its address into
`~/.config/khy/speech-address.md`, adds the `speech:` entry to your config (the old one is kept as `assistant.yaml.bak`) and
proves it: it speaks a sentence to the server and prints what came back. The address and the key are never printed.
`--wav FILE` uses your own recording; `--key FILE` adds a key file if the server needs one.

## Trying the assistant on real asks

`python3 tools/agent/assistant_trial.py` gives the assistant six everyday asks on a fresh copy of the starter game (an enemy that chases,
walk faster, a coin with a sound, fix a broken script, explain a node graph, make the crates red) and judges each from the files, not from
the model's own words: PASS, PARTIAL or FAIL with the cause, in `runs/assistant-trial/REPORT.md`. Every transcript is kept next to it.
It needs the built `khy_check` (the Lua checker). `--ask chase fix` runs only those.

### What the assistant knows about the open project

The engine's tools find projects by name. The project you have open is added to that list under its folder name (`KHY_OPEN_PROJECT`, set by the
assistant), also when it lives in no `games/` folder, and the assistant is told that name. A model that writes `.` or the folder path for
"the open project" gets it. After every write or edit of a `.lua` file the Lua checker's answer (line and column) comes back with the result.

### Checks the assistant gets for free

After it writes a `.lua` file the answer carries the Lua checker's result and an **API check**: a call such as `audio.PlayTone` that is not in the
API reference (`docs/api/lua/*.yaml`) comes back with the nearest real names, and a call that exists only in another game's own code
(`player.speedScale` is Chaos Buddies') says so. A `run` of another game than the open project is refused, and a run's errors are split into
the script's own and the headless renderer's, with a hint for the usual Lua messages (a nil global, a function that does not exist).

`assistant_trial.py --repeat 3` runs every ask three times and counts the passes: one run of a small model is noise.

## What the panel shows and sets

- **Pills** under the text box: the engine's tools, the manual, the skills, web search (Claude models only) and each MCP
  server in your config, with whether it answered. Click a pill to leave it out of the next question.
- **Steps**: how many requests one task may make; 0 means no limit. **Spend cap**: stop a task at this cost in dollars;
  0 means off. In the config: `maxSteps`, `maxCostUSD`.
- **Limits** (config, or a model's own entry, which wins; G134): `resultCap` (characters of one tool answer the model
  sees, 4000), `skillCap` (of one skill, 16000), `textLimit` (of one attached text file, 100000) and `buildMinutes` (how
  long a `buildCommand` build may run, 60). Raise one where `tools/agent/assistant_limits.py` counts cut answers or
  stopped builds in your sessions; a model with a large context can take a bigger `resultCap`.
- Claude models see the pictures their `shot` and `run` tools take, stream their answers and notes, and reuse cached
  request starts. Every request's tokens are logged in `~/.cache/khy/assistant-usage.jsonl`.

**C++, builds and releases.** When the game needs C++, the assistant finds and reads the code and changes the game's
`src/` or the engine, with your yes for every engine file (Undo puts them back). `build` compiles it (the config's
`buildCommand`, for example a script that builds on another computer, else the local build folder), then it asks to
restart the editor. `export` makes the open game's release with every asset in it, after your yes. It never changes its
own tools or settings.

**Pictures as proof.** With the editor open, the assistant can put a picture in the chat with a short question (its
`show` tool): you answer **Yes**, or **No** with a few words about what is different, and it goes on from your answer.
Click a picture to see it big. Asking "show me" gets one at any time.

**Restarting the editor.** Saved scripts apply by themselves. When a change only takes effect on the next start (a rebuilt
game program, a setting read at start), the assistant says why and asks **Restart the editor now?** On **Restart now**
it finishes its answer, the editor saves the scene and code tabs, closes and opens the same project again, and the
conversation is still there. Other unsaved work (a node graph, a clip, a level) keeps the editor open and says so.
The popped-out chat window can't restart the editor.

