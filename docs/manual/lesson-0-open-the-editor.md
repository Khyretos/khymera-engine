# Lesson 0: open the editor and look around

You will: start the editor, look at the projects list, and learn what the parts of the window are. No typing.
Time: 5 minutes.

Tags (docs/lessons/feel/proof-tags.md): everything here is **[theory]** until the independent mouse-test replay passes it. The pictures were taken by a mouse-driven run (`tools/editor/lessons_shots.py`, 2026-11-24) and are the proof that the screens look like this, not that every step passes.

Every picture on this page was taken from the real editor on a real graphics card (Vulkan), by a program that
moved the mouse and clicked like a person ("driver-clicked").

## Start it [theory]

1. Double-click **Kreative Kompas Engine** in your application menu (the icon with the compass).
2. The editor opens on the **Projects** page: a list of every game and demo. On the left is the **Scene** list, on
   the right the **Inspector**, at the bottom the game's own panel with **Problems** and **Output**.

![The Projects page right after start](lessons-media/lesson0-01-projects-page.jpg)

## Pick a project [theory]

1. At the top of the page click **New project**. A small box opens with the kinds of project you can start from.
2. Click **3D base**. It is a finished little 3D game: a floor, five steps and a character that walks and jumps.
   Type a name for it (for example `my first game`) and press **Create**. Your new project appears in the list;
   click it. On the right you see what it is made of: how many scripts, how much code, and its notes
   (**IDEA.md**, **README.md**, **TASKS.md**).

![The project you made, picked: what it is, what it is made of, its notes](lessons-media/lesson0-02-project-picked.jpg)
*(This picture still shows the old Starter Game card; it is retaken at the next click-through.)*

3. Look at the yellow line **Not built yet**, if you see it. A project must be built once before the editor can
   open it, and the button **Open in editor** stays grey until then. Hover it and it says what it does. Ask whoever
   installed the engine to build it (it is the command `./kke build starter_game`).

![Open in editor is grey for a project that is not built yet](lessons-media/lesson0-03-open-in-editor.jpg)

> [!NOTE]
> Needing a command here is a known problem. It is number G9 in [the gaps list](../lessons/EDITOR-GAPS.md).
> Once a project is built, double-click it (or press **Open in editor**) and it starts with the editor around it.
> The words in these steps ("New project", "3D base", "Create") are [theory] until a click-through on the real
> launcher confirms them.

## The parts of the window [theory]

| Where | What it is | Try it |
|---|---|---|
| Left edge, icons | **Views**: one job each (Scene, Code, Graph, Procedural, Animation, Assets, UI) | Click the cube icon: the Assets view. Click the first icon to come back to Scene. |
| Left, next to the icons | The side bar: the things in your game, your files, search | Open the **View** menu and click **Files** (or click the little page icon at the top of the left bar: its tip says Files) to see your game's folder. |
| Middle | Your game, running | Open **Scene** and look: the character stands in a field. |
| Right | The **Inspector**: every number of what you clicked | Click something in the Scene list, then look right. |
| Bottom | **Problems** and **Output**: messages from the game | Leave it alone unless it shows a red number. |
| Top | Menus: **File**, **Edit**, **View**, **Run**, **Help**, and the **Play** button | Open **Help**. |

![The left bar after clicking Files](lessons-media/lesson0-04-left-files.jpg)

![The Assets view of the showcase: the left bar says No game folder, the Asset tab at the bottom says No model picked](lessons-media/lesson0-05-left-assets.jpg)

![The Scene view: the running game in the middle](lessons-media/lesson0-06-left-scene.jpg)

> [!TIP]
> Lost? Press ++ctrl+p++ and type what you want ("manual", "play", "export"). The box at the top of the window
> does the same.

Next: [Lesson 1: your first game](lesson-1-first-game.md).
