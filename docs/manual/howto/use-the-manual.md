# Use the manual and the API reference

This manual is in three places, with the same pages: in the program's own folder (no internet needed), on the
website, and as Markdown files in the repository (`docs/`). Here is how to find an answer quickly.

## 1. Open it

| From | Do |
|---|---|
| the editor | **Help > Manual**, or ++shift+f1++. It opens in your web browser from `runtime/manual/index.html`. |
| the editor, on a function | put the cursor on it and press ++f1++ (**Help > Docs on This**): the Docs panel opens on it |
| the play folder | open `runtime/manual/index.html` in any browser |
| the internet | the docs site, the same pages |
| the repository | `docs/`: every page is a Markdown file; `docs/manual/SUMMARY.md` is the table of contents |

## 2. Find a page

- **The side bar** lists the parts of the book: Getting started, Your first game, How-to guides, the Editor,
  Scripting in Lua, C++, each engine system, the Cookbook, AI and tools, Backends, Performance, Reference, Lessons.
  Click the arrow next to a chapter to see its sections.
- **The search box** at the top of the side bar searches every page as you type (press ++slash++ to jump to it).
  Results show the part and the heading they were found under; ++enter++ on "Every result" opens the full search page.
- **On this page**, on the right, lists the page's headings; the one you are reading is lit.
- At the bottom of each page: **Previous** and **Next** in reading order, and **Pages that link here**.

## 3. Look up a function

1. Open [Lua API](../../reference/lua-api.md): one card per table (`physics`, `audio`, `ui`...). Type in the filter box.
2. Each table's page starts with what it is for, then a **Functions** table (what it gives back, the call, what it
   does), then each function in full: its parameters with types and defaults, what it gives back, its errors, an
   example and the cookbook recipes that use it.
3. The [Function index](../../reference/functions.md) lists every name A to Z, Lua and C++ together.
4. In any Lua example in this manual, click an engine function's name to land on its entry.

```lua
-- Every coloured, underlined name below is a link to its page in the Lua API.
local id = audio.sound("sounds/bonk.wav")
audio.play(id, { pos = Vec(0, 1, 0), volume = 0.8 })
hook.Add("Think", "spin", function(dt) end)
```

## 4. From the command line, or for an AI

```bash
./kke docs physics box        # searches every page and every project's notes: file and line
python3 tools/lessons/lessons.py find jump feel   # the lessons: what worked, with the numbers
```

- Every page has its Markdown next to it: the same address ending in `.md` (the **Markdown** button at the top).
- `llms.txt` at the manual's root lists every page for AI tools, and `contents.html` is the whole table of contents.
- The [AI assistant](../../ASSISTANT.md) in the editor reads this manual to answer you.

```figure
src: ../media/howto/assistant.jpg
caption: Asked "How do I make a cutscene with the camera?", the assistant opened the Timeline panel and looked it up in the manual.
alt: The editor with the Assistant tab on the right answering a question, and the Timeline panel open below the game.
1 @ 88,3.3: The **Assistant** tab, next to the inspector.
2 @ 86,12: Your question, and the tools it used (the live editor, the docs).
3 @ 86,25: Its answer, with the manual page it came from.
4 @ 66,70.3: It opened the **Timeline** panel for you.
```

> [!NOTE]
> If the manual can't answer a question, that is a bug in the manual: the answer gets added to the right page, so the
> next person finds it.
