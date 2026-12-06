# Lesson 7: give the editor an AI helper

**[proven]** on a step means: on 2026-12-06 a test that points, clicks and types inside the editor (not with a physical
mouse) did it, on a hidden screen with a software GPU, and its pictures were looked at. The AI in that test was the
**stand-in model** that ships with the engine (`tools/agent/standin_model.py`): it plays fixed answers, so no key and no
account were needed. With a real AI the steps are the same; only the answers' words differ. **[theory]** means nobody did
it that way.

You will connect the assistant (the chat at the lower right of the editor) to an AI, check that it answers, and let it show
you where something is in your game and change a line for you. Time: about 10 minutes, plus making an account with an AI
company if you have none.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Assistant** | The chat in the editor. You ask about your game in your own words; it reads your project and the manual to answer. |
| **Model** | The AI that does the thinking: a big hosted one (Claude, OpenAI's models) or one on your own computer. |
| **API key** | A secret password from the AI company that lets the editor ask its model. Treat it like a password. |
| **Config** | One small text file that says which model to use: `assistant.yaml`. |

## Before you start: pick a model

- **Easiest:** a big hosted model. Follow [Connect a hosted AI (easy)](../setup/assistant-frontier.md) up to its step 3: get a
  key, save it in `.config/khy/claude.key` (or `openai.key`) in your home folder, and copy `tools/agent/assistant.example.yaml`
  to `.config/khy/assistant.yaml`. Those steps happen outside the editor and are **[theory]** here (no account in the test).
- **On your own computer, no key:** [Advanced: a model on your own computer](../setup/assistant-local.md).

## Steps

Open your game in the editor first, as in [Lesson 0](lesson-0-open-the-editor.md).

1. **[proven]** **Open your game.** On the Projects page click **All projects** on the left, click your game's card, then
   **Open** on the right. The editor opens around the game.
2. **[proven]** **Open the assistant.** Click the **Assistant** tab at the lower right. Without a model set up it shows a
   card with **Try again** and **AI setup guide**; the guide opens the page above inside the editor.

![The Assistant tab open at the lower right](lessons-media/lesson7-assistant.jpg)
*The Assistant tab at the lower right*

3. **[proven]** **Test the connection.** Click the **plug** button at the top left of the assistant. It asks the model one
   short question and writes what works and what does not, one line each: the model, the speech server, the MCP servers.
   **OK: Model ... answered** means the brain is connected. Speech and MCP are optional.

![Test connection: the model answered](lessons-media/lesson7-test-connection.jpg)
*Test connection: "OK: Model Stand-in (scripted): answered"*

4. **[proven]** **Look at your config.** Click the **gear**, then **Edit the config file**. The file in use opens in the Code
   view, with a form beside the text. Change the model here if you want another one.
5. **[proven]** **After a change, press reload** (the circular arrow next to the gear).
6. **[proven]** **Say hello.** Click the box at the bottom of the assistant, type `What can you do for me?` and press **Enter**.
   Each tool it uses shows as a grey line; its answer follows.
7. **[proven]** **Let it show you where.** Ask `Where is the jump code?`. The assistant searches your scripts, opens the file
   in the Code view and marks the lines with a short note. The mark pulses at first, then stays until you click it.

![The jump lines marked in the Code view](lessons-media/lesson7-where-is-jump.jpg)
*"Where is the jump code?": the file opens with the jump lines marked*

8. **[proven]** **Let it change a line.** Ask for a change to some lines. The assistant does not touch the file: it shows the
   change as a **diff** above the code (red lines go, green lines come) with **Accept** and **Reject**.
9. **[proven]** **Click Accept.** The new lines go into the file, not saved yet: **Ctrl+Z** in the text takes them back,
   **Ctrl+S** saves. **Reject** leaves the file as it was.

![A suggested change with Accept and Reject](lessons-media/lesson7-suggest-diff.jpg)
*A suggested change: read it, then Accept or Reject*

10. **[proven]** **Mistakes show up by themselves.** A Lua file with a typo is listed under **Problems** at the bottom, with
    its file and line, without installing anything.

## If something goes wrong

| You see | What to do |
|---|---|
| The plug is red, **Not connected** | Click the plug again and read its lines; the table in [the easy guide](../setup/assistant-frontier.md) says what each means. |
| **No assistant config / no models listed** | The file must be at `.config/khy/assistant.yaml` (or in your project as `assistant.yaml`) and list at least one model; press reload. |
| The answer says it could not mark a file | Ask again, naming the file (`scripts/player.lua`); then tell us: the mark should always open the file. |

## What was actually tried

- [proven] Steps 1-10 with the stand-in model, by clicking and typing in the editor (tools/editor/uitest/ai_proof.py,
  `tools/editor/uitest/run.sh ai`). Its first run found a real bug: the mark named the file from the engine folder and the
  editor could not open it ("can't read games/.../player_jump.lua"); fixed in `LiveLinkModule::resolveFile`, test
  `AgentLink.AnAiToolsFileIsFoundFromTheProjectOrTheEngineFolderAboveIt`.
- [theory] A real Claude or OpenAI key, and a local model: not available in the test. Their set-up is in the three guides.
