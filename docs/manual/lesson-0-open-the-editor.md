# Lesson 0: open the editor and look around

You will: start the editor, look at the projects list, and learn what the parts of the window are. No typing.
Time: 5 minutes.

Tags (docs/lessons/feel/proof-tags.md): a step is **[proven]** when a mouse-driven run did it and its pictures were looked at (the New project steps: builds 43 and 44, 2026-11-25); the rest is **[theory]**. The pictures were taken by a mouse-driven run (`tools/editor/lessons_shots.py`, 2026-11-24) and are the proof that the screens look like this, not that every step passes.

Every picture on this page was taken from the real editor on a real graphics card (Vulkan), by a program that
moved the mouse and clicked like a person ("driver-clicked").

## Start it [theory]

1. Double-click **Kreative Kompas Engine** in your application menu (the icon with the compass).
2. The editor opens on the **Projects** page: a list of every game and demo. On the left is the **Scene** list, on
   the right the **Inspector**, at the bottom the game's own panel with **Problems** and **Output**.

![The Projects page right after start](lessons-media/lesson0-01-projects-page.jpg)

## Make a project

1. **[proven]** At the top of the page click **New project**. A box called **A new game** opens.
2. **[proven]** Click the **Name** field and type a name, for example `my first game`. Under the fields the box shows the folder the game will get.
3. Under **Start with** are tiles, two to a row; each shows its name and the start of what it holds (hover a tile to read all of it):

   | Where | Tile | Picture on it |
   |---|---|---|
   | top row, left | **Blank** (picked already): nothing but one script | a sheet of paper |
   | top row, right | **3D base**: a character that walks and jumps in a small world | a cube |
   | second row | **2D base**, **2D top-down dungeon** | four small squares |
   | third row | **2D side-scroller dungeon**, **2D isometric dungeon** | four small squares |
   | bottom | **Scribble Dungeon in three views** | four small squares |

   Click **3D base**. **[theory]** for this tile; the test runs picked **Blank** and **2D top-down dungeon**.

![The New project box: Name, Folder, the Start with tiles, Make and open](lessons-media/lesson0-new-project-box.jpg)
*The New project box (build 43). **Make and open** lights up once there is a name.*

4. **[proven]** Click **Make and open**. The game's folder is made and the editor opens on your project.

If you open one of the engine's own games from the list instead: click it, and on the right you see what it is made of. **[theory]** A game that is not built yet shows a yellow line **Not built yet**; then the button builds it first (**Build and open**), or, in older builds, **Open in editor** stays grey until someone has built it with the command `./kke build starter_game`.

![Open in editor is grey for a project that is not built yet (an older build)](lessons-media/lesson0-03-open-in-editor.jpg)
*Open in editor is grey for a project that is not built yet (an older build)*

> [!NOTE]
> Needing a command is a known problem in builds from source. It is number G9 in [the gaps list](../lessons/EDITOR-GAPS.md).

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

Next: [Lesson 0b: a floor, a cube and a ball](lesson-0b-shapes-and-physics.md).
