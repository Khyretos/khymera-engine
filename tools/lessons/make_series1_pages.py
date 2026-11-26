#!/usr/bin/env python3
"""Writes docs/manual/lesson-2-top-down.md, lesson-3-isometric.md and lesson-4-side-scroller.md.

The code blocks on those pages are cut out of kits/2d_*/scripts/dungeon_game.lua by marker lines, never typed again, so a page
can not drift from the kit. `--check` rewrites nothing and fails when a page differs from what this would write.

Every lesson starts from a Blank project: Kenney's pictures are imported (they land in assets/textures/), then New script, and the
kit's script with the picture paths changed to match (imported()). tools/lessons/check_series1_import.py runs the pages' scripts as
typed, with the files the pages' tables name.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
CHECK = "--check" in sys.argv


# The kit loads its pictures from scripts/kenney/ and assets/kenney/; Import puts them in assets/textures/, found by their bare name.
IMPORT_CHANGES = [
    ('"kenney/" .. name', "name"),
    ('"kenney/', '"'),
    ("assets/kenney/tilesheet.png", "assets/textures/tilesheet.png"),
    ("; the licence file is in scripts/kenney/.", "."),
    ("; the licence files are in scripts/kenney/.", "."),
    ("Kenney's Scribble Dungeons (https", "Kenney's Scribble Dungeons and Scribble Platformer (https"),   # the door is Platformer's
    ('"weapon_spear.png"', '"item_spear.png"'),                                                              # the kit renamed it; the download has this name
]


def imported(lines):
    """The kit's script as a reader of an IMPORT page types it: without its sound lines (the page adds one sound at the end, step by step)
    and without its kit only lines (the note for a kit opened before its dungeon is made; a page's reader makes the dungeon first)."""
    text = "\n".join(l for l in lines if not l.rstrip().endswith(("-- sound", "-- kit only")))
    text = text.replace("Art and sounds: Kenney", "Art: Kenney")
    for old, new in IMPORT_CHANGES:
        text = text.replace(old, new)
    if "kenney/" in text:
        raise SystemExit("an imported() script still names a kenney/ folder")
    return text.split("\n")


def cut(lines, start, end, extra=0):
    """The lines from the first one containing `start` to the first one containing `end` after it (plus `extra` more)."""
    i = next(n for n, l in enumerate(lines) if start in l)
    j = next(n for n in range(i, len(lines)) if end in lines[n])
    block = lines[i:j + 1 + extra]
    return "\n".join(block)


GLOSSARY = """## What the words mean

| Word | What it is |
|---|---|
| **Project** | One folder with everything of your game: pictures, scripts, the dungeon you made. |
| **Tile** | One small square picture. A level is made of many tiles, like a mosaic. |
| **Tile picture** | One big picture that holds many tiles side by side (a *sheet*). The editor cuts it into tiles. |
| **Script** | A text file of instructions the game reads while it runs. Ours is written in a language called Lua. |
| **Sprite** | One picture that is drawn on the screen and can move: the bean, a coin, a sword. |
| **Body** | An invisible box the game pushes around and stops at walls. A sprite follows a body. |
| **Problems tab** | A list at the bottom of the editor. When your script has a mistake, the mistake appears here. |
"""

DUNGEON_ROWS = [("Scribble Dungeons", "Tilesheet", ["tilesheet.png"]),
                ("Scribble Dungeons", "PNG/Default (64px)/Characters", ["green_character.png", "green_hand.png", "red_character.png"]),
                ("Scribble Dungeons", "PNG/Default (64px)/Items", ["weapon_sword.png", "weapon_bow.png", "weapon_arrow.png"])]


def table(rows):
    return "\n".join(f"   | {pack} | `{folder}` | " + ", ".join(f"`{f}`" for f in files) + " |" for pack, folder, files in rows)


IMPORT_START = """1. {p}Open the editor and click **New project** at the top of the Projects page. Click the **Name** field and type a
   name (for example `{name}`). Under **Start with**, **Blank** (the first tile, top left, with a sheet-of-paper picture) is already picked.
2. {p}Click **Make and open**. The editor opens on your new project, with nothing in it. That is right.
3. **Get Kenney's pictures** (once; keep the folders for later lessons). In your web browser open
   [Scribble Dungeons](https://kenney.nl/assets/scribble-dungeons), click **Download** and unpack the zip file. Do the same with
   [Scribble Platformer](https://kenney.nl/assets/scribble-platformer). Both are free for anyone (CC0, public domain).
   The files this lesson needs:

   | In the pack | Folder | Files |
   |---|---|---|
{files}

4. {drop}**Import them.** Click the **Assets** view (the box icon on the left edge), then **Import**. In the window that opens, go to the first
   folder, select its files (hold ++ctrl++ and click each) and click **Open**. A small **Import** window lists them; click its **Import**
   button. Do this once for each folder of the table. (Or drag the files from your file manager onto the editor window: they are copied
   at once.) The line at the bottom of the editor says **Imported ... as assets/textures/...**. Keep the names as they are: the script
   asks for them by name.
5. {p}Only now press ++ctrl+shift+p++, type `2D` and press **Enter**. The **2D** tab opens at the bottom. (Import first: the 2D tab reads the
   list of pictures once, gap G78. If a picture is missing from the list, close the project and open it again.)
6. {p}In the 2D tab find **Tile picture**. Click the **Picture** box, click `assets/textures/{sheet}` in the list, leave **Tile size** at 64
   and click **Add tile picture**. The editor says how many tiles it cut the sheet into.
"""


def page(spec):
    kit = (ROOT / "kits" / spec["kit"] / "scripts" / "dungeon_game.lua").read_text().split("\n")
    kit = imported(kit)
    out = [f"# {spec['title']}", "", spec["intro"], ""]
    out += ["**Needs build b48 or newer** (older builds have no **New script** button and do not find imported pictures).", ""]
    if spec.get("clicked"):
        out += ["> [!NOTE]", f"> {spec['clicked']} Steps marked **[proven]** were done by that run and its pictures were looked at; the rest is **[theory]**",
                "> (see [proof tags](../lessons/feel/proof-tags.md)). The game was also run and looked at without the editor:", f"> {spec['proven']}", ""]
    else:
        out += ["> [!WARNING]",
                "> **[theory]** Nobody has clicked through this page yet. Every step is what *should* happen, written from the kit and from",
                "> the earlier lessons' pictures. A step becomes **[proven]** only after a mouse-driven run followed it and its pictures were",
                "> looked at (see [proof tags](../lessons/feel/proof-tags.md)). The game itself *was* run and looked at without the editor:",
                f"> {spec['proven']}", ""]
    out += ["> [!NOTE]", "> The script exactly as typed on this page, in a Blank project with the table's pictures in `assets/textures/`, also ran headless on builds 48 and 49",
            "> with no script error and no missing picture, and its pictures were looked at (a test <!-- tools/lessons/check_series1_import.py -->, 2026-11-25).", ""]
    out += [GLOSSARY, "## Build the world (clicking)", ""]
    mark = "**[proven]** " if spec.get("clicked") else ""
    drop = "**[proven]** by dragging the files onto the window; the **Import** button's file window is **[theory]**. " if spec.get("clicked") else ""
    out.append(IMPORT_START.format(name=spec["name"], files=table(spec["files"]), sheet=spec["files"][0][2][0], p=mark, drop=drop).rstrip("\n"))
    out.append(spec["world"])
    opening = [f"1. {mark}Open the **Code** view (the `</>` icon on the left edge) and click **New script** in the **Files** list. Type `dungeon_game` in the",
               "   **Script name** box and click **Make**. The file `scripts/dungeon_game.lua` opens, with a few starting lines in it.",
               f"2. {mark}Click in the text, press ++ctrl+a++ (select everything) and then **Delete**. ++ctrl+z++ brings it back."]
    out += ["", "## Type the game (the Code tab)", "", *opening,
            f"3. {mark}Type the pieces below one after another into the empty file, in this order, exactly as shown: the spaces at the start of a line only make it",
            "   easier to read, but keep them so your lines line up with the page. The pieces are parts of one script, so the game only works once the",
            "   last piece is in. Press ++ctrl+s++ now and then to save. When you have typed them all, go to **Play it** below.",
            ""]
    n = 0
    for part in spec["parts"]:
        n += 1
        title, words, start, end, extra = part
        block = cut(kit, start, end, extra)
        if "---@type" in block:
            words += " The line ending in `---@type integer?` carries a note for the editor's checker: `current` holds a whole number, or nothing (`nil`)."
        out += [f"### Piece {n}: {title}", "", words, "", "```lua", block, "```", ""]
    if spec.get("typed_pictures"):
        out += [spec["typed_pictures"], ""]
    out += ["## Play it", "", spec["play"], ""]
    if spec.get("pictures"):
        proof = spec["proof"].replace(" The clicks above are **[theory]**.", "") if spec.get("clicked") else spec["proof"]
        out += ["## What it looks like (headless, frame-locked)", "", proof, ""]
        for pic, text in spec["pictures"]:
            out += [f"![{text}](lessons-media/{pic}.jpg)", f"*{text}*", ""]
    out += ["## Make a mistake on purpose, and fix it", "", spec["mistake"], ""]
    out += [SOUND, ""]
    out += ["## What you have", "", spec["have"], ""]
    out += ["## What is not there yet (so you are not surprised)", "", spec["gaps"], ""]
    out += ["## The whole script", "", "This is the finished file, the kit's script, loading the pictures from `assets/textures/`, where Import puts them. It is only here so you can compare yours with it.", "",
            "```lua", "\n".join(kit).rstrip("\n"), "```", ""]
    return "\n".join(out)


SOUND = """## Add a sound

**Needs the build after batch 52** (older builds can not play a project's own sound file, gap G89). **[theory]** by mouse; checked without
the editor <!-- tools/lessons/check_series1_import.py --sound -->.

1. Download Kenney's [RPG Audio](https://kenney.nl/assets/rpg-audio) pack (free, CC0) and unpack it.
2. Drag `handleCoins.ogg` (in the pack's `Audio` folder) onto the editor window, or use **Assets > Import**. The bottom line says it landed in
   `assets/sounds/handleCoins.ogg`.
3. In the **Code** view find the line that ends in `got = got + 1 end` (the coins) and add one line of code inside it, so it ends in
   `got = got + 1; audio.play("assets/sounds/handleCoins.ogg") end`. Press ++ctrl+s++.
4. Press **Play** and walk into a coin: it clinks.
5. Say whose sound it is: change `Art: Kenney (kenney.nl), CC0` in the screen's words to `Art and sounds: Kenney (kenney.nl), CC0`.

The 2D kits in **New project** come with more of Kenney's sounds wired in (steps, sword, bow, hits, the door): open one and look for `sfx(`."""

MISTAKE = """Programmers make small mistakes all the time. Reading the message is a skill, so let us make one on purpose.

1. In the **Code** view find the line that starts `if input.held("move.left") then`. Change `held` into `helld` (one letter too many).
   Press ++ctrl+s++ to save.
2. Press **Play**. The bean no longer answers to the keys. (The view stops following it too, so it may even be off the screen.)
3. Click the **Problems** tab at the bottom. A red entry appears: the **file** (`dungeon_game.lua`), a **line number** and the message
   `attempt to call a nil value (field 'helld')`. In plain words: "you asked the game to do `helld`, and there is no such thing." Above it, a
   yellow row from the editor's checker says the same, more kindly: `input.helld is not an engine function; did you mean input.held?`
4. **Click the yellow row.** The editor jumps to that line. Compare the word in the message with the word on the line: it is the word
   you typed, `helld`. Take the extra *l* away so it reads `held`, press ++ctrl+s++. No new red entry appears and the bean walks again (the old entry can stay in the list).

The same message shape (`attempt to call a nil value (field 'xxx')`) always means: *the name xxx is spelled wrong or does not exist.*"""

TOPDOWN = dict(
    kit="2d_topdown",
    clicked="Clicked and typed by a test inside the editor (not with a physical mouse) on build 48 on 2026-11-25: every typed line matched the page, the hero was walked through all five coins (a program held the keys, steering by where the hero stood), the locked door and \"Level won!\" were seen, and a click on the Problems row jumped to the line with the mistake. One line changed after that run: `local current = 1` got its checker note (the run showed a yellow warning there); checked with lua-language-server 3.19 (no warnings) and headless, not retyped by mouse.",
    files=DUNGEON_ROWS + [("Scribble Platformer", "PNG/Default", ["tile_door.png"])],
    name="my dungeon from above",
    title="Lesson 2: a dungeon seen from above (2D top-down)",
    intro="""You make a small dungeon game seen from above, like a map. A green bean walks through rooms, picks up **5 coins**, beats red
beans with a **sword** or a **bow**, and presses ++e++ at the door. The door only opens when you have all 5 coins.
The art is Kenney's *Scribble Dungeons* (CC0). The game shows the credit on screen: "Art: Kenney (kenney.nl), CC0".

You start from a **Blank** project, import Kenney's pictures and type the whole script yourself. The finished game is the same as the
**2D top-down dungeon** kit in **New project**.""",
    proven="the finished script ran headless on a made dungeon: the bean walks, the sword and bow differ, E at the door with fewer coins shows \"The door is locked\", with 5 of 5 it shows \"Level won!\" (pictures in the proof folder, 2026-11-25). Those runs were of the script before the settings were added; the script with the settings ran again headless for 150 frames at their starting values with no error. Moving the sliders and boxes has not been tried.",
    world="""7. **[proven]** Scroll down in the 2D tab to **Dungeon**. **View** is already **Top-down**, and **Floor tile** `1` and **Wall tile** `7` are already
   the pale cream floor and the brown plank wall (the two colour boxes under them show the colours): leave them as they are. Walls and floor
   differ on purpose, in colour and in brightness. Click **Make dungeon**. The dungeon appears in the game view at once. The same **Seed**
   always makes the same dungeon; **New seed** makes another.
8. **[proven]** Scroll the 2D tab back to the top and click **Save** (beside **Fit**). The dungeon is kept in your project (`twod_project.json`); the script below reads it.

![Step 4: the pictures dropped on the window; the bottom line says where they went](lessons-media/lesson2-b48-dropped.jpg)
*Step 4: the pictures dropped on the window; the bottom line says where they went*

![Step 6: the picture list](lessons-media/lesson2-b48-picture-list.jpg)
*Step 6: the picture list*

![Step 7: Make dungeon, the dungeon in the game view](lessons-media/lesson2-b48-made.jpg)
*Step 7: Make dungeon, the dungeon in the game view*""",
    typed_pictures="""![New script: the name typed, Make](lessons-media/lesson2-b48-new-script.jpg)
*New script: the name typed, then Make*

![All sixteen pieces typed and saved](lessons-media/lesson2-b48-typed.jpg)
*All sixteen pieces typed and saved*""",
    pictures=[("lesson2-headless", "The finished top-down game: the bean with the bow (after pressing 2), red beans, the coin counter and the credit")],
    proof="**[proven]** for the finished script only: it ran without the editor on a made dungeon on 2026-11-25 (build of the lessons branch), with no script error, and this picture was looked at. The clicks above are **[theory]**.",
    parts=[
        ("what the file is", "Three lines of comment at the very top say what the file is and whose pictures it uses. A line that starts with `--` is a *comment*: words for people, the game skips it. Always keep the credit line: Kenney made these pictures.",
         "-- dungeon_game.lua", "-- Credit:", 0),
        ("the settings", "Two lines at the very top. `twod.pixelsPerUnit(64)` says: one tile is 64 dots on the screen, which is the size of Kenney's pictures, so they are drawn sharp and not stretched. `twod.background(...)` paints the paper colour behind everything (the three numbers are red, green and blue, from 0 to 1).",
         "twod.pixelsPerUnit(64)", "twod.background(", 0),
        ("the game's settings: tick boxes and sliders", "These lines let you change the game **without touching the code**. `tune.flag` makes a **tick box**: its words in order are the setting's short name, whether it starts ticked (`true`), the label you see, and a sentence of help. `tune.number` makes a **slider**: the short name, the starting number, the smallest, the biggest, the label and the help. So `speed = tune.number(\"speed\", 4, 1, 12, ...)` is a slider called **Walk speed** that starts at 4 and goes from 1 to 12. Here: tick boxes for the **Sword** and the **Bow**, and sliders for **Walk speed** and **Red bean speed**. We keep all of them in one little function, `settings()`, which hands back their values *as they are right now*. The last line calls it once, so the editor already lists the settings before you press Play. To use them, click the game's row at the top of the scene tree and look in the Inspector **[theory]**; what you choose is kept in `tuning.json`.",
         "-- The game's settings", "settings()                                      -- declared now", 0),
        ("a message while there is no dungeon", "`ui.open` puts a little page on the screen. This one says what to do when you forgot to make a dungeon. We wrap it in a small function, `waitingNote`, so the page only appears when the last piece calls it: not behind a title menu in a game you send to a friend. The lines between `<style>` and `</style>` say where the words sit and how big they are. The words after `--` are comments.",
         "-- Until a dungeon exists", "</body></rml>]])", 0),
        ("the pictures", "`local function start(d)` opens a block of instructions that runs once the dungeon exists. `d` is the dungeon: where you start, the enemies, the coins, the exit. `picture` is a little helper of ours that loads one Kenney picture under a name. `smooth = true` blends the dots, which is right for hand-drawn art.",
         "local function start(d)", 'picture("arrow"', 0),
        ("the bean, the hand and the weapons", "A **body** is the invisible box that cannot walk through walls. `gravity = 0` because we look from above, so nothing falls. A **sprite** is the picture; `body = hero` glues it to the body. The hand and the weapons are separate pictures we move ourselves. `visible = i == 1` hides every weapon except the first.",
         "-- The hero:", "local current = 1", 0),
        ("the red beans", "A `for` loop does the same thing for every item of a list. Here it makes one body and one sprite for every red bean the dungeon placed (two in every room).",
         "-- The red beans: two", "enemies[i] = {", 1),
        ("the coins and the door", "Five coins, each one a picture from the tile sheet (picture number 116). `got` counts the ones you picked up. The door is one picture at the exit.",
         "-- The coins:", 'twod.sprite { atlas = "door"', 0),
        ("the keys", "`input.define` gives an action a name and a key: **A D W S** walk, **1** the sword, **2** the bow, **J** attacks, **E** uses the door. The last words (`dpad_left`...) are the same actions on a game controller. People can change them later in the game's settings.",
         "-- The controls", 'input.define("use.exit"', 0),
        ("the words on the screen", "A second little page: the top line (weapon, coins, red beans left), a red note line, the label above the door, and Kenney's credit at the bottom. The `#top`, `#note`... parts say where each one sits and how it looks.",
         "-- The words on screen", "</body></rml>]])", 0),
        ("the things we remember", "`facing` remembers which way the bean looks. `swing` is a little timer for the sword. `won` becomes true at the end. `beat(e)` is a tiny helper: a beaten red bean loses its picture and its body is parked far away. `near(a, b, r)` answers: are these two points closer than `r`? (The walking speed is not here: it comes from its slider, every frame.)",
         "local facing = Vec(1, 0)", "local function near", 0),
        ("every frame: walking and choosing a weapon", "`hook.Add(\"Tick\", ...)` says: run this block again and again, many times a second. `dt` is the tiny time since the last time. The first two lines read the settings: `s` is what `settings()` says now, and `speed` comes from the **Walk speed** slider. Then we read the keys into `want`, a little arrow that says where the player wants to go, make it one step long (`normalized`), and give it to the body as a speed. Keys 1 and 2 swap the weapon in hand, if that weapon is ticked on; if the weapon in your hand gets switched off, the other one is picked, or none.",
         'hook.Add("Tick", "dungeon_game"', "for i, x in ipairs(weapons) do twod.set(x.sprite, { visible = i == current }) end", 0),
        ("attacking: the sword and the bow", "J starts a swing (it lasts 0.3 seconds), if you hold a weapon at all. With the bow it also lets an arrow go. Then the hand and the weapon are put in front of the bean, turned the way it looks; while the sword swings, its angle sweeps from one side to the other.",
         "local hx, hy", "twod.set(w.sprite, { pos = handPos + facing", 0),
        ("hitting the red beans, and the arrows", "For every red bean still alive: the sword hits it if it is within reach in front of you while swinging; an arrow hits it if it flies into it. A red bean that sees you (closer than 5) walks towards you, as fast as the **Red bean speed** slider says. The arrows fly 12 steps a second and vanish at a wall or after one second.",
         "-- A sword hits what", "if a.life <= 0 then twod.remove(a.sprite)", 1),
        ("coins, the door and the 5-coin rule", "Walking into a coin removes it and adds one to `got`. The door only opens with every coin: `missing` is how many are left. Standing at the door with E and `missing` above zero does not win; it shows a hint for 2.5 seconds. With none missing, E sets `won`. The note line says \"Need 2 more coins\", \"The door is locked...\" or \"Level won!\". The last lines keep the label above the door and the camera on the bean.",
         "-- Coins: walk into one.", "twod.camera(hx, hy, 10)", 2),
        ("starting the game", "A last little hook looks every frame: with no dungeon yet it puts the waiting message on screen; the moment there is one it closes the message and calls `start(d)` once.",
         "local started = false", "end)", 0),
    ],
    play="""1. **[proven]** Press **Play** (the triangle at the top), from the Code view is fine. If the game's title menu shows, choose **Play** on it (or press **Enter**). The bean appears in the first room on a paper background, with the top line and the
   credit visible.
2. **[proven]** Walk with **A D W S**. Press **1** or **2** to swap sword and bow, **J** to attack. Beat red beans, collect the 5 coins.
3. **[proven]** Walk to the door. With fewer than 5 coins the label says "Need N more coins"; press **E** and a red hint says the door is locked.
   With 5 of 5, **E** shows "Level won!".

![In Play: the bean in the first room, the words on screen](lessons-media/lesson2-b48-play.jpg)
*In Play: the bean in the first room, the words on screen*

![E at the door without the coins](lessons-media/lesson2-b48-locked.jpg)
*E at the door without the coins*

![All five coins, E at the door](lessons-media/lesson2-b48-won.jpg)
*All five coins, E at the door*""",
    mistake=MISTAKE.replace("1. In the **Code**", "1. **[proven]** In the **Code**").replace("2. Press **Play**. The bean", "2. **[proven]** Press **Play**. The bean").replace("3. Click the **Problems** tab", "3. **[proven]** Click the **Problems** tab").replace("4. **Click the yellow row.**", "4. **[proven]** **Click the yellow row.**") + "\n\n![The click on the yellow row put the cursor on line 99, before helld](lessons-media/lesson2-b48-jumped.jpg)\n*The click on the yellow row put the cursor on line 99, at helld*",
    have="A top-down dungeon game of about 200 lines you typed yourself, with Kenney's art and credit on screen. Keep this project: you can go on from it in the next lesson. (The editor can not save a project as a starter kit yet.)",
    gaps="""- The editor does not yet let you paint solid walls by hand in this view the way the lesson on tile pictures describes; the dungeon panel makes the walls.
- Enemies are simple: they walk towards you and never hurt you. A game with health is a later lesson.""",
)

ISO = dict(
    kit="2d_iso",
    clicked="Clicked and typed by a test inside the editor (not with a physical mouse) on build 50 on 2026-11-25: every typed line matched the page with no errors and no warnings, the hero was walked through all five coins (a program held the keys, steering by where the hero stood), the locked door and \"Level won!\" were seen, and a click on the Problems row jumped to the mistake. The first mistake below was rewritten after that run (the old one changed nothing you could see); it was checked without the editor.",
    files=DUNGEON_ROWS + [("Scribble Platformer", "PNG/Default", ["tile_door.png"])],
    name="my dungeon on the diagonal",
    title="Lesson 3: the same dungeon drawn on the diagonal (2D isometric)",
    intro="""The same game as lesson 2, but drawn *isometric*: the floor is a diamond, like a board game seen from a corner. The trick:
the game still thinks on a flat, top-down grid (that is where the walls stop you), and only the **pictures** are drawn on the diamond.
`twod.isoScreen` is the function that turns "a place on the flat grid" into "where to draw it on the diamond".

You start from a **Blank** project, import Kenney's pictures and type the whole script yourself (if you did lesson 2, you have the
pictures already). The finished game is the same as the **2D isometric dungeon** kit in **New project**.""",
    proven="the finished script ran headless on an isometric dungeon: diamond rooms, the bean, red beans, coins, sword and bow with a readable arrow, the door with \"Exit (E)\", and the 5-coin rule (pictures in the proof folder, 2026-11-25). Those runs were of the script before the settings were added; the script with the settings ran again headless for 150 frames at their starting values with no error. Moving the sliders and boxes has not been tried.",
    world="""7. **[proven]** Scroll down in the 2D tab to **Dungeon**. Click the round button **Isometric** beside **View**. **Floor tile** `1` and **Wall tile** `7` are
   already the pale cream floor and the brown plank wall: leave them (they differ on purpose, in colour and in brightness). Click **Make dungeon**.
   The rooms appear as a diamond in the game view. The walls still block on a hidden flat grid.
8. **[proven]** Scroll the 2D tab back to the top and click **Save** (beside **Fit**). The dungeon is kept in the project.

![Step 7: Make dungeon with Isometric picked](lessons-media/lesson3-b50-made.jpg)
*Step 7: Make dungeon with Isometric picked*""",
    typed_pictures="""![All fourteen pieces typed and saved](lessons-media/lesson3-b50-typed.jpg)
*All fourteen pieces typed and saved*""",
    pictures=[("lesson3-headless", "The finished isometric game on the diamond")],
    proof="**[proven]** for the finished script only: it ran without the editor on a made dungeon on 2026-11-25 (build of the lessons branch), with no script error, and this picture was looked at. The clicks above are **[theory]**.",
    parts=[
        ("what the file is", "Three lines of comment at the very top say what the file is and whose pictures it uses. A line that starts with `--` is a *comment*: words for people, the game skips it. Always keep the credit line: Kenney made these pictures.",
         "-- dungeon_game.lua", "-- Credit:", 0),
        ("the settings", "`pixelsPerUnit(32)`: on a diamond, a tile is 64 dots wide but only 32 high per step, so one *unit* is 32 dots. `background` is the paper.",
         "twod.pixelsPerUnit(32)", "twod.background(", 0),
        ("the game's settings: tick boxes and sliders", "These lines let you change the game **without touching the code**. `tune.flag` makes a **tick box**: its words in order are the setting's short name, whether it starts ticked (`true`), the label you see, and a sentence of help. `tune.number` makes a **slider**: the short name, the starting number, the smallest, the biggest, the label and the help. So `speed = tune.number(\"speed\", 4, 1, 12, ...)` is a slider called **Walk speed** that starts at 4 and goes from 1 to 12. Here: tick boxes for the **Sword** and the **Bow**, and sliders for **Walk speed** and **Red bean speed**. We keep all of them in one little function, `settings()`, which hands back their values *as they are right now*. The last line calls it once, so the editor already lists the settings before you press Play. To use them, click the game's row at the top of the scene tree and look in the Inspector **[theory]**; what you choose is kept in `tuning.json`.",
         "-- The game's settings", "settings()                                      -- declared now", 0),
        ("a message while there is no dungeon", "Same as before (a little function the last piece calls), but it asks for the **Isometric** view.",
         "local waiting ", "</div></body></rml>]])", 0),
        ("the pictures and `screen`", "`screen(p)` is the key helper of this lesson: give it a point on the flat grid and it returns where that point is drawn on the diamond. Every sprite below is put at `screen(...)` of its flat place.",
         "local function start(d)", 'picture("arrow"', 0),
        ("the bean, the hand and the weapons", "The body lives on the flat grid (`pos = d.start`); the picture lives on the diamond (`pos = screen(d.start)`). Each frame we will move the picture to where the body is.",
         "-- The hero:", "twod.set(w.sprite, { visible = i == 1 })", 1),
        ("the red beans, coins and door", "Same idea: the bodies of the red beans are flat, their pictures are placed with `screen`. The coins use cell 116 of the tile sheet. The door sits at `screen(d.exit)`.",
         "local current = 1", 'twod.sprite { atlas = "door"', 0),
        ("the keys", "The same keys as lesson 2: A D W S walk, 1 and 2 swap the sword and the bow, J attacks, E uses the door.",
         'input.define("move.left"', 'input.define("use.exit"', 0),
        ("the words on the screen", "The same screen page as lesson 2.",
         "local hud = ui.open", "</body></rml>]])", 0),
        ("the things we remember, and turning a direction", "Besides `facing`, `swing`, `won` and `arrows` (the walking speed comes from its slider), there is `drawnAngle(at, dir)`: a direction on the flat grid points a *different* way on the diamond, so to turn the sword and the arrows the right way we ask where two points land with `screen` and measure that.",
         "local facing = Vec(1, 0)", "return -math.atan(s.x, s.y)", 1),
        ("every frame: walking and attacking", "The flat part is just like lesson 2: read the settings and the keys, set the body's speed, pick a weapon that is ticked on. Then the **picture** is moved to `screen(hp)`, where `hp` is the body's flat place. The sword, the hand and the arrows are placed in front of the bean the same way.",
         'hook.Add("Tick", "dungeon_game"', "twod.set(w.sprite, { pos = screen(hp + facing * 0.95)", 0),
        ("hitting the red beans, and the arrows", "All the distance tests (`near`) use the flat grid, where things really are. Only the pictures use `screen`. The arrows fly in the flat direction and are drawn at `screen(a.pos)`, turned with `drawnAngle`.",
         "for _, e in ipairs(enemies) do", "if a.life <= 0 then twod.remove(a.sprite)", 1),
        ("coins, the door and the 5-coin rule", "As in lesson 2: walk into a coin, count `got`; the door opens only when `missing` is zero; E with coins missing shows a hint. The camera follows the bean's *drawn* place (`screen(hp)`), and the \"Exit (E)\" label is placed over the door's drawn place.",
         "for i = #coins, 1, -1 do", "twod.camera(cam.x, cam.y, 10)", 2),
        ("starting the game", "The waiting hook, now checking that the dungeon is an isometric one (`d.view == \"isometric\"`). Until it is, the waiting message is on screen.",
         "local started = false", "end)", 0),
    ],
    play="""1. **[proven]** Press **Play**. If the game's title menu shows, choose **Play** on it (or press **Enter**). Diamond rooms with cream floors and brown walls appear; the bean stands in the first one, holding a sword.
2. **[proven]** Walk with **A D W S** (on the flat grid, so \"up\" goes up-right on the screen). Press **2** for the bow and **J**: an arrow flies along the grid.
3. **[proven]** Collect the 5 coins, go to the door, press **E**. With coins missing: a hint. With all five: \"Level won!\".

![In Play: the bean on the diamond](lessons-media/lesson3-b50-play.jpg)
*In Play: the bean on the diamond*

![E at the door without the coins](lessons-media/lesson3-b50-locked.jpg)
*E at the door without the coins*

![All five coins, E at the door](lessons-media/lesson3-b50-won.jpg)
*All five coins, E at the door*""",
    mistake="""The special mistake of this lesson is putting a picture at the **flat** place instead of the **drawn** place.

1. In the **Code** view find the line `twod.set(heroSprite, { pos = screen(hp) })` (in the piece that runs every frame). Change `screen(hp)`
   into `hp`. Press ++ctrl+s++.
2. Press **Play**. The bean is gone from its room; only its sword is left, and the sword moves when you walk. The picture is now put where the
   *flat* grid says, which is somewhere else on the screen. **No message** appears in the Problems tab: the script is correct Lua, only wrong in
   meaning. (Checked without the editor.)
3. That is the lesson: when a picture is not where it should be, look for the line that places it and ask: did I use `screen(...)`?
   Put `screen(hp)` back, save, and the bean returns to the room.

![The mistake, run without the editor: the sword alone in the room](lessons-media/lesson3-mistake-flat.jpg)
*The mistake, run without the editor: only the sword is in the room*

For a mistake that *does* show a message, use the one from lesson 2: change `held` into `helld` on the line `if input.held("move.left") then`,
read the rows in **Problems** and click the yellow one: the editor jumps to that line. Fix it and save. **[proven]**

![The click on the yellow row put the cursor on the mistake](lessons-media/lesson3-b50-jumped.jpg)
*The click on the yellow row put the cursor on the mistake*""",
    have="An isometric dungeon game made from the same rules as lesson 2, with one new idea: think flat, draw on the diamond.",
    gaps="""- The diamond's walls are made of a hidden flat grid; you cannot yet paint solid walls on the diamond itself (gap in [the gaps list](../lessons/EDITOR-GAPS.md)).
- Pictures are drawn in order of their `z` number, not of how far down the diamond they are, so a bean standing behind a tall thing may be drawn in front.""",
)

SIDE = dict(
    kit="2d_side",
    clicked="Clicked and typed by a test inside the editor (not with a physical mouse) on build 51 on 2026-11-25: Wall tile 61 typed and saved, every typed line matched the page with no errors and no warnings, the bean walked, jumped and attacked, both mistakes behaved as written and a click on the Problems row jumped to the mistake. The way through to the door (all five coins) was not walked in this run.",
    files=[("Scribble Platformer", "Spritesheet", ["spritesheet_default.png"]),
           ("Scribble Platformer", "PNG/Default", ["character_roundGreen.png", "character_handGreen.png", "character_roundRed.png", "item_sword.png",
                                                    "item_bow.png", "item_spear.png", "item_arrow.png", "tile_coin.png", "tile_door.png"])],
    name="my dungeon from the side",
    title="Lesson 4: a dungeon from the side (2D side-scroller)",
    intro="""A game seen from the side, like Mario: the bean **falls**, **walks left and right** and **jumps**. You collect **5 coins**, beat red
beans with the **sword**, the **bow** or the **spear**, or by **jumping on their heads**, and press ++e++ at the door once you have all 5 coins.
The art is Kenney's *Scribble Platformer* (CC0); the credit is on the screen.

You start from a **Blank** project, import Kenney's pictures (all from his *Scribble Platformer*) and type the whole script yourself. The
finished game is the same as the **2D side-scroller dungeon** kit in **New project**; only the bricks come from Kenney's own sheet instead of the
kit's two-brick picture.""",
    proven="the finished script ran headless on a side-view dungeon: the bean stands on brick, the spear reaches far, jumping on a red bean beats it (18 beans left became 17), and the 5-coin rule works at the door (pictures in the proof folder, 2026-11-25). Those runs were of the script before the settings were added; the script with the settings ran again headless for 150 frames at their starting values with no error (the bean walks right and picks up a coin, 1 of 5). Moving the sliders and boxes has not been tried.",
    world="""7. **[proven]** Scroll down in the 2D tab to **Dungeon**. Click the round button **Side-scroller** beside **View**. Click in the **Wall tile** box, press
   ++ctrl+a++ and type `61`: that is the brick in Kenney's sheet (sixth row, sixth picture). Leave **Floor tile** at `1` (from the side, the open
   places are left empty, so it is not drawn). Click **Make dungeon**. A row of brick chambers appears, joined by tunnels, with gravity on.
8. **[proven]** Scroll the 2D tab back to the top and click **Save** (beside **Fit**). The dungeon is kept in your project (`twod_project.json`); the script below reads it.

![Step 7: 61 typed into Wall tile](lessons-media/lesson4-b51-wall.jpg)
*Step 7: 61 typed into Wall tile*

![Step 7: Make dungeon, brick chambers in the game view](lessons-media/lesson4-b51-made.jpg)
*Step 7: Make dungeon, brick chambers in the game view*""",
    typed_pictures="""![All fifteen pieces typed and saved](lessons-media/lesson4-b51-typed.jpg)
*All fifteen pieces typed and saved*""",
    pictures=[("lesson4-headless", "The finished side-scroller game, typed as on this page: the bean with the bow on Kenney's brick (tile 61)")],
    proof="**[proven]** for the finished script only: it ran without the editor on build 48 on a made side-view dungeon with Kenney's sheet (2026-11-25), with no script error, and this picture was looked at. The clicks above are **[theory]**.",
    parts=[
        ("what the file is", "Three lines of comment at the very top say what the file is and whose pictures it uses. A line that starts with `--` is a *comment*: words for people, the game skips it. Always keep the credit line: Kenney made these pictures.",
         "-- dungeon_game.lua", "-- Credit:", 0),
        ("the settings", "`pixelsPerUnit(64)` makes one tile 64 dots; `background` is the paper.",
         "twod.pixelsPerUnit(64)", "twod.background(", 0),
        ("the game's settings: tick boxes and sliders", "These lines let you change the game **without touching the code**. `tune.flag` makes a **tick box**: its words in order are the setting's short name, whether it starts ticked (`true`), the label you see, and a sentence of help. `tune.number` makes a **slider**: the short name, the starting number, the smallest, the biggest, the label and the help. So `jump = tune.number(\"jump\", 11, 4, 20, ...)` is a slider called **Jump strength** that starts at 11 and goes from 4 to 20. We keep all of them in one little function, `settings()`, which hands back their values *as they are right now*. The last line calls it once, so the editor already lists the settings before you press Play. To use them, click the game's row at the top of the scene tree and look in the Inspector **[theory]**; what you choose is kept in `tuning.json`.",
         "-- The game's settings", "settings()                                      -- declared now", 0),
        ("a message while there is no dungeon", "A little function the last piece calls when there is no dungeon yet; it asks for the **Side-scroller** view.",
         "-- Until a dungeon exists", "</div></body></rml>]])", 0),
        ("the pictures", "Nine pictures are loaded in one go from a list: each name in the list is also the name of a picture file you imported.",
         "local function start(d)", 'picture(name, name', 1),
        ("the bean, the hand and the three weapons", "This time the body has **no** `gravity = 0`, so gravity pulls it down and the floor tiles hold it up. The three weapons are a list; each one has a `reach` (how far it hits). The bow has no reach: it shoots arrows instead.",
         "-- The hero:", "twod.set(w.sprite, { visible = i == current })", 1),
        ("the red beans, the coins and the door", "The red beans have gravity too, so they stand on the floor. Coins and the door are pictures; the door is lifted a little (`+ Vec(0, 0.4)`) so it stands on the floor.",
         "-- The red beans: two", 'twod.sprite { atlas = "tile_door"', 0),
        ("the keys", "**A D** walk, **Space** jumps, **1 2 3** pick sword, bow or spear, **J** attacks, **E** uses the door.",
         "-- The controls", 'input.define("use.exit"', 0),
        ("the words on the screen", "The same screen page as in the other lessons.",
         "local hud = ui.open", "</body></rml>]])", 0),
        ("the things we remember", "`facing` is 1 (right) or -1 (left), `swing` is a little timer for the weapon, `won` becomes true at the end. `beat(e)` removes a beaten red bean's picture and parks its body far away. (The walking speed and the jump are not here any more: they come from the settings, every frame.)",
         "local facing, swing, won, hint", "twod.velocity(e.body, 0, 0)", 1),
        ("every frame: walking and jumping", "The first two lines read the settings: `s` is what `settings()` says now, and `speed` and `jump` come from the two sliders, so moving a slider changes the game while it runs. Walking changes only the **sideways** speed (`want * speed`) and keeps the **up and down** speed (`vy`), because gravity owns that one. A jump is allowed only when `twod.state(hero).ground` says the bean stands on something: then we give it an upward speed. Keys 1, 2 and 3 only work for weapons that are ticked on; if the weapon in your hand gets switched off, the next one that is on is picked, or none.",
         'hook.Add("Tick", "dungeon_game"', "for i, w in ipairs(weapons) do twod.set(w.sprite, { visible = i == current }) end", 0),
        ("attacking: sword, bow and spear", "J swings the sword, shoots an arrow, or pushes the spear out and back (`reachOut`), if you hold a weapon at all. Each weapon is drawn in a different way so you can tell them apart: the sword is short and swings, the bow stays upright, the spear is long and flat.",
         "local hx, hy", "twod.set(w.sprite, { pos = Vec(handPos.x", 0),
        ("hitting the red beans: jump on them!", "The new line is the one starting `elseif s.stomp and vy < -0.5`: if **Jump on enemies** is ticked and the bean is **falling** (`vy` below zero) and is right above a red bean's head, the red bean is beaten and the bean bounces up. Sword and spear hit what is in front within `reach`; arrows hit what they fly into.",
         "for _, e in ipairs(enemies) do", "if a.life <= 0 then twod.remove(a.sprite)", 1),
        ("coins, the door and the 5-coin rule", "Same rule as in the other lessons. The top line is built from the settings, so it names only the weapons that are on. The camera sits a little above the bean (`hy + 1`), so you see more of what is ahead.",
         "for i = #coins, 1, -1 do", "twod.camera(hx, hy + 1, 10)", 2),
        ("starting the game", "The waiting hook, as before: the message while there is no dungeon, then the game.",
         "local started = false", "end)", 0),
    ],
    play="""1. **[proven]** Press **Play**. If the game's title menu shows, choose **Play** on it (or press **Enter**). The bean drops onto the brick floor with the sword in hand.
2. **[proven]** **A D** walk, **Space** jumps, **1 2 3** swap the weapon, **J** attacks. Land on a red bean's head: it is beaten and you bounce (**[theory]** for the head landing).
3. Collect the 5 coins and go to the door. With coins missing, **E** shows a hint; with all five, \"Level won!\".
4. **Try the settings** **[theory]**: press **F2**, click the game's row at the top of the scene tree, and in the Inspector move
   **Jump strength** to 18, then untick **Spear**. Press **Play**: you jump much higher and key **3** does nothing.

![In Play: the bean on the brick floor with the sword](lessons-media/lesson4-b51-play.jpg)
*In Play: the bean on the brick floor with the sword*

![3, then J: the spear thrust, 17 red beans left](lessons-media/lesson4-b51-spear.jpg)
*3, then J: the spear thrust, 17 red beans left*""",
    mistake="""The special mistake of this lesson is forgetting gravity.

1. **[proven]** In the **Code** view find `local hero = twod.body { pos = d.start, size = Vec(0.7, 1.0) }`. Add `, gravity = 0` before the last `}`,
   so it reads `{ pos = d.start, size = Vec(0.7, 1.0), gravity = 0 }`. Press ++ctrl+s++.
2. **[proven]** Press **Play**. The bean still walks, but **Space** does nothing: without gravity it never rests on the ground, so the game
   thinks it is in the air (and walking off a ledge, it would stay up there). No message appears in **Problems**: the script is correct, it
   just says "no gravity".
3. **[proven]** Take `, gravity = 0` away again, save, and **Space** jumps again.

For a mistake that *does* show a message, use the one from lesson 2: change `held` into `helld` on the line `if input.held("move.left") then`,
read the rows in **Problems** (a red `attempt to call a nil value (field 'helld')` and a yellow one from the checker) and click the yellow
one: the editor jumps to that line. Fix it and save. **[proven]**

![The click on the yellow row put the cursor on the mistake](lessons-media/lesson4-b51-jumped.jpg)
*The click on the yellow row put the cursor on the mistake*""",
    have="A side-scrolling dungeon game with jumping, three weapons, jump-on-enemy and the 5-coin door.",
    gaps="""- You cannot yet paint platforms by hand into the generated dungeon from the editor's picture (gap in [the gaps list](../lessons/EDITOR-GAPS.md)).
- A bean that falls into a tunnel too narrow for it simply stops; there is no way to climb out except by jumping.""",
)


DUNGEON = dict(
    kit="2d_dungeon",
    clicked="Clicked and typed by a test inside the editor (not with a physical mouse) on build 51 on 2026-11-25: every typed line matched the page with no errors and no warnings in the Code view, and the level was won in all three views (in the top-down and isometric views a program held the keys, steering by where the hero stood; in the side view it put the hero at each coin and at the door, because it can not steer through a view with gravity). One line changed after that run (`local b = body {...}`, to remove a checker note); checked with the engine's Lua checker and headless.",
    files=DUNGEON_ROWS + [("Scribble Platformer", "PNG/Default", ["tile_door.png", "tile_coin.png", "item_spear.png"])],
    name="my scribble dungeon",
    title="Lesson 5: Scribble Dungeon in three views (the whole game)",
    intro="""This is the game from lessons 2, 3 and 4 as **one script for all three views**. You make the dungeon once in the 2D panel, choose how it is drawn (**Top-down**, **Isometric** or
**Side-scroller**), and the same script plays it: a green bean with a **sword**, a **bow** and a **spear**, **two red beans in every room**, **five coins**, and a door at the exit that opens
only when you have **all five** and press ++e++. In the side view you can also beat a red bean by **jumping on its head**. The art is Kenney's *Scribble Dungeons* and *Scribble Platformer* (CC0); the
credit is on the screen.

To change the view later: 2D panel > Dungeon > **View** > pick another > **Make dungeon** > **Save**. The script does not change; it reads the view from the dungeon, and when the dungeon changes the game rebuilds itself.

You start from a **Blank** project, import Kenney's pictures (two more than in lessons 2 and 3) and type the whole script yourself. The
finished game is the same as the **Scribble Dungeon in three views** kit in **New project**.""",
    proven="the finished script ran headless in all three views with frame-locked input tapes <!-- tools/lessons/check_dungeon_game.py -->: sword, bow and spear, the door locked with no coins and won with five, and in the side view the jump-kill (red beans left 18 became 17). The pictures below are from that run (2026-11-25).",
    world="""7. **[proven]** Scroll down in the 2D tab to **Dungeon**. Click the round button beside **View** for the view you want to start with: **Top-down** (already
   chosen), **Isometric** or **Side-scroller**. **Enemies per room** `2`, **Coins** `5`, **Floor tile** `1` and **Wall tile** `7` are already right
   (the cream floor and brown walls differ on purpose, in colour and in brightness). Click **Make dungeon**: the dungeon appears in the game view.
8. **[proven]** Scroll the 2D tab back to the top and click **Save** (beside **Fit**). The dungeon, with its view, is kept in your project (`twod_project.json`); the script below reads it.

![Step 7: Make dungeon, the top-down dungeon in the game view](lessons-media/lesson5-b51-made.jpg)
*Step 7: Make dungeon, the top-down dungeon in the game view*""",
    parts=[
        ("what the file is", "Four lines of comment say what the file is and whose pictures it uses. The words after `--` are comments. Always keep the credit line: Kenney made these pictures.",
         "-- dungeon_game.lua", "-- Credit:", 0),
        ("the paper", "`twod.background(...)` paints the paper colour behind everything (red, green, blue, each from 0 to 1).",
         "twod.background(", "twod.background(", 0),
        ("the game's settings: tick boxes and sliders", "These lines let you change the game **without touching the code**. `tune.flag` makes a **tick box**: its words in order are the setting's short name, whether it starts ticked (`true`), the label you see, and a sentence of help. `tune.number` makes a **slider**: the short name, the starting number, the smallest, the biggest, the label and the help. So `speed = tune.number(\"speed\", 4, 1, 12, ...)` is a slider called **Walk speed** that starts at 4 and goes from 1 to 12. Here: tick boxes for the **Sword**, the **Bow**, the **Spear** and **Jump on enemies**, and sliders for **Jump strength**, **Walk speed** and **Red bean speed** (the jump ones only matter in the side view). We keep all of them in one little function, `settings()`, which hands back their values *as they are right now*. The last line calls it once, so the editor already lists the settings before you press Play. To use them, click the game's row at the top of the scene tree and look in the Inspector **[theory]**; what you choose is kept in `tuning.json`.",
         "-- The game's settings", "settings()                                      -- declared now", 0),
        ("a message while there is no dungeon", "`ui.open` puts a little page on the screen: this one says what to do if you forgot to make a dungeon. It sits in a small function, `waitingNote`, that the last piece calls.",
         "-- Until a dungeon exists", "</div></body></rml>]])", 0),
        ("one script, three views", "`start(d)` runs once the dungeon exists; `d` is the dungeon, and `d.view` says how it is drawn. Three yes/no answers, `iso` and `side`, decide everything that differs: the size of a world unit on the screen (`ppu`, 32 dots on a diamond, 64 otherwise), how big the pictures are (`k`), and **`screen`**: where a point of the dungeon's flat grid is drawn. In the isometric view `screen` turns it into a place on the diamond; in the other two it is just the point itself.",
         "local function start(d)", "local k = iso and 1.4", 0),
        ("keeping track of what the game makes", "The game notes every picture (`sprite`) and every body (`body`) it makes in the list `made`. The last line, `screen`, says where a point of the dungeon is drawn: on the diamond in the isometric view, as it is in the others. When you make the dungeon again with another view or seed, the game takes all of them away and builds itself again for the new dungeon; without the list the old bean would stay where the old dungeon put it.",
         "-- Everything this game makes is noted", "local function screen(p)", 0),
        ("the pictures", "`picture` loads one Kenney picture under a name. `smooth = true` blends its dots, right for hand-drawn art.",
         "-- Pictures: each one", 'picture("door"', 0),
        ("the bean, the hand and the three weapons", "The hero is a **body** that cannot walk through walls. `gravity = side and 1 or 0`: gravity only in the side view; from above or on the diamond nothing falls. The picture is placed with `screen(...)`. The three weapons are a list; each has a `reach` (how far it hits) and a `width` (how wide). The bow has no reach: it shoots arrows.",
         "-- The hero: a body", "twod.set(w.sprite, { visible = i == current })", 1),
        ("the red beans", "A `for` loop does the same for every red bean the dungeon placed: two in every room.",
         "-- The red beans: two", "enemies[i] = {", 1),
        ("the coins and the door", "Five coins and the door at the exit. In the side view the door is lifted a little so it stands on the floor.",
         "-- The coins: five", 'sprite { atlas = "door"', 0),
        ("the keys", "**A D W S** walk (in the side view only **A** and **D**), **Space** jumps in the side view, **1 2 3** pick the sword, the bow or the spear, **J** attacks, **E** uses the door. The last words (`dpad_left`...) are the same actions on a game controller.",
         "-- The controls", 'input.define("use.exit"', 0),
        ("the words on the screen", "A second little page: the top line (weapon, coins, red beans left), a red note line, the label above the door and Kenney's credit.",
         "-- The words on screen", "</body></rml>]])", 0),
        ("the things we remember", "`facing` is which way the bean looks. `swing` times the sword. `won` becomes true at the end. `beat(e)`: a beaten red bean loses its picture and its body is parked far away. `near(a, b, r)` asks whether two points are closer than `r`. `drawnAngle` turns a direction of the flat grid into the angle a picture must turn to point that way *as drawn*: on the diamond the same direction looks different.",
         "local facing = Vec(1, 0)", "return -math.atan(s.x, s.y)", 1),
        ("every frame: walking, jumping and choosing a weapon", "`hook.Add(\"Tick\", ...)` runs again and again; `dt` is the tiny time since the last time. The first lines read the settings (`speed` and `jump` come from their sliders). The keys make `want`, a little arrow of where the player wants to go. In the side view the sideways speed is set and the up and down speed is left to gravity, and a jump is allowed only when `twod.state(hero).ground` says the bean stands on something. Everywhere else both speeds are set. Keys 1, 2 and 3 swap to a weapon that is ticked on; if the one in your hand gets switched off, the next one that is on is picked, or none.",
         'hook.Add("Tick", "dungeon_game"', "for i, x in ipairs(weapons) do twod.set(x.sprite, { visible = i == current }) end", 0),
        ("attacking: the sword, the bow and the spear", "J starts a swing that lasts 0.3 seconds. The bow also lets an arrow go. The spear's hand reaches out and back (`thrust`). Then the hand and the weapon are put in front of the bean, turned the way it looks; the sword's angle sweeps across during the swing. The side view draws them its own way: the sword and bow flip to face left, the spear lies flat.",
         "local hx, hy", "twod.set(w.sprite, { pos = screen(handPos + facing * (current == 3", 1),
        ("hitting the red beans, and the arrows", "For every red bean still alive: the sword or the spear hits it if it is *ahead* of the bean (`along`, how far in front) and not too far to the side (`across`); in the side view landing on its head beats it too, if **Jump on enemies** is ticked (`vy` below zero: falling), and you bounce. An arrow hits what it flies into and stops at a wall. A red bean that sees the hero (closer than 5.5) walks towards him; in the side view only sideways.",
         "for _, e in ipairs(enemies) do", "if a.life <= 0 then twod.remove(a.sprite)", 1),
        ("coins, the door and the 5-coin rule, and the camera", "Walking into a coin removes it and adds one to `got`. The door only opens with every coin: `missing` is how many are left; E with some missing shows a hint for 2.5 seconds, with none missing it sets `won`. The note says \"Need 2 more coins\", \"The door is locked...\" or \"Level won!\". The camera goes on the bean (a little above it in the side view) and the \"Exit (E)\" label above the door. The last lines are what `start` hands back: a little function that takes everything away again (pictures removed, bodies parked far away, the screen page closed) when the dungeon is made again.",
         "-- Coins: walk into one.", "ui.close(hud)", 2),
        ("starting the game, and starting it again", "A last little hook looks at the dungeon every frame. With none yet it shows the waiting message; the moment there is one it closes the message and calls `start(d)`. It remembers a `signature` (the view, where you start and where the door is, how many coins); when you make the dungeon again and the signature changes, it calls the old game's clean-up function and starts a new game for the new dungeon.",
         "-- The game starts the moment a dungeon exists", "end)", 0),
    ],
    play="""1. **[proven]** Press **Play**. If the game's title menu shows, choose **Play** on it (or press **Enter**). The bean appears in the first room, drawn the way you chose, with the top line and the credit on the screen.
2. **[proven]** Walk with **A D W S** (or **A D** and **Space** in the side view). Press **1**, **2**, **3** for the sword, the bow and the spear, **J** to attack. Beat red beans, collect the five coins.
3. **[proven]** Walk to the door. With fewer than five coins the label says "Need N more coins" and **E** shows the red hint; with all five, **E** shows "Level won!".
4. **[proven]** Try the other views: change **View** in the Dungeon section, **Make dungeon**, **Save**, **Play** again.

![Top-down: all five coins, E at the door](lessons-media/lesson5-b51-won-topdown.jpg)
*Top-down: all five coins, E at the door*

![Step 4: Isometric picked, Make dungeon again](lessons-media/lesson5-b51-change-view.jpg)
*Step 4: Isometric picked, Make dungeon again*

![Isometric: E at the door without the coins](lessons-media/lesson5-b51-locked-iso.jpg)
*Isometric: E at the door without the coins*

![Isometric: won](lessons-media/lesson5-b51-won-iso.jpg)
*Isometric: won*

![Side view: won (the test put the hero at the coins and the door)](lessons-media/lesson5-b51-won-side.jpg)
*Side view: won (the test put the hero at the coins and the door)*""",
    proof="A test script <!-- tools/lessons/check_dungeon_game.py --> runs the kit in all three views, headless, with input tapes (keys played in game frames, so a busy computer changes nothing), and fails when a run reports an error. The door and jump pictures start the bean beside the door or above a red bean (one line of the script is changed in the temporary copy; the kit is not changed) so a tape can reach them. Looked at on 2026-11-25:",
    pictures=[
        ("lesson5-topdown-1", "top-down: the green bean in a cream room with the sword in hand, red beans in the next rooms; `Sword in hand` and `coins 0/5` on the top line, Kenney's credit bottom left"),
        ("lesson5-topdown-2", "top-down, spear in hand (3, then J): the spear lies long and thin in front of the bean, thrust out"),
        ("lesson5-topdown-3", "top-down, bean beside the door, no coins, E: the red note says `The door is locked: collect 5 more coins first!` and the door's label reads `Exit (E)`"),
        ("lesson5-topdown-4", "top-down, bean beside the door, all five coins counted, E: `Level won! Coins 5 of 5`"),
        ("lesson5-iso-1", "isometric: the same game on diamonds; the bean in a diamond room with a sword, red beans in the others"),
        ("lesson5-iso-2", "isometric, spear thrust along the diagonal"),
        ("lesson5-iso-3", "isometric, the door locked: the same red note with the door on its diamond"),
        ("lesson5-iso-4", "isometric, `Level won! Coins 5 of 5`"),
        ("lesson5-side-1", "side-scroller: the bean stands on the floor of the first chamber with the sword, a coin floats above, and the top line adds `Space jump, land on a bean`"),
        ("lesson5-side-2", "side-scroller, bow in hand and J: an arrow flies ahead of the bean"),
        ("lesson5-side-3", "side-scroller, spear thrust flat in front of the bean"),
        ("lesson5-side-4", "side-scroller jump-kill, before: the bean is in the air above the red beans; `red beans left 18`"),
        ("lesson5-side-5", "side-scroller jump-kill, after: the bean has landed on a red bean's head; `red beans left 17`"),
        ("lesson5-side-6", "side-scroller, at the door with all five coins, E: `Level won! Coins 5 of 5`"),
    ],
    mistake=MISTAKE.replace("1. In the **Code**", "1. **[proven]** In the **Code**").replace("2. Press **Play**. The bean", "2. **[proven]** Press **Play**. The bean").replace("3. Click the **Problems** tab", "3. **[proven]** Click the **Problems** tab"),
    have="The whole game as one script of about 270 lines and a dungeon made in the 2D panel, playable in three views. Keep the project: [Lesson 6](lesson-6-send-to-a-friend.md) sends it to a friend. **[proven]** for the script, in the check run.",
    gaps="""- The view is chosen when the dungeon is made (the panel's **View**), not in the game: switching means **Make dungeon** again. A key that changes the view while you play would need the three dungeons side by side in the project (not built).
- The red beans only chase and never hurt you, and there is no health: a game with damage is a later lesson.
- Painting walls by hand into the generated dungeon from the editor is still missing (gap in [the gaps list](../lessons/EDITOR-GAPS.md)).""",
)

PAGES = {"lesson-2-top-down.md": TOPDOWN, "lesson-3-isometric.md": ISO, "lesson-4-side-scroller.md": SIDE, "lesson-5-scribble-dungeon.md": DUNGEON}

bad = 0
for fname, spec in PAGES.items():
    text = page(spec)
    path = ROOT / "docs" / "manual" / fname
    if CHECK:
        if not path.exists() or path.read_text() != text:
            print(f"{fname}: differs from the kit"); bad += 1
    else:
        path.write_text(text)
        print(f"wrote {fname}")
sys.exit(1 if bad else 0)
