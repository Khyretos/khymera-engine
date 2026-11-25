# Lesson 0: open the editor and look around

You will: start the editor, make a project, and learn what the parts of the window are. No code.
Time: 5 minutes.

Tags (docs/lessons/feel/proof-tags.md): a step is **[proven]** when a mouse-driven run did it and its pictures were looked at
(builds 43 and 44, 2026-11-25); the rest is **[theory]**. Every picture is from the real editor, taken by a program that moved
the mouse and clicked like a person.

## Start it

1. **[theory]** Double-click **Kreative Kompas Engine** in your application menu (the icon with the compass).
2. **[proven]** The first window is the **launcher**, titled **Kreative Kompas Engine**. It is not the editor yet. You see:

   | Where | What it shows |
   |---|---|
   | top right | **New project** and **Open folder...** |
   | left | **Your projects** (**Recent**, **All projects**) and **Project folders** (your own **Kreative Kompas Projects** folder, **Add a folder...**) |
   | middle, the first time | **Welcome! Let's make your first game.** with **Make my first game**, and a line saying the finished games and demos are separate downloads |
   | right | **Pick a game**: click a game's card to see it here, double-click to open it |

![The launcher the first time: Welcome in the middle, New project top right](lessons-media/lesson0-b54-download-launcher.jpg)
*The launcher of the editor download the first time (batch 54, a test without the mouse). **Retake on the next build:** newer downloads show one row less on the left.* <!-- retake: the launcher no longer lists the program that runs the projects -->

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

If you downloaded a finished game or demo too: unpack it, press **Open folder...** and pick its folder to see how it is made. **[theory]**

## The editor, after Make and open

**[proven]** The editor opens around your game. This picture is of a **2D top-down dungeon** project; your game shows in the middle instead, and a **Blank** or **3D base** project has one more tab at the bottom (**Rigid bodies (Jolt)**).

![The editor after Make and open: Scene and Project on the left, the game in the middle, Inspector and Assistant on the right](lessons-media/lesson0-b44-editor.jpg)
*The editor after **Make and open** (build 44)*

| Where | What it is | Try it **[theory]** |
|---|---|---|
| Far left, a column of icons | The **views**, one job each: **Scene** (game pad), **Code** (`</>`), **Graph**, **Procedural**, **Animation**, **Assets** (box), **UI**. At the bottom: **Manual** (book), **Welcome** (house), **Editor settings** (gear). Hover an icon to read its name. <!-- source: EditorShellUi.cpp activityBar --> | Click `</>`, then the game pad to come back. |
| Left, top | The **Scene** panel: what is in your game now (a new **Blank** project: the game itself and a **Camera**). | Click **Camera**. |
| Left, bottom | The **Project** panel: your game's files and folders. | Open the `scripts` folder. If the panel is gone: **View** menu, **Show Project Files**. |
| Middle | Your game, running, seen through the editor. | Look. |
| Right | The **Inspector**: every number of what you clicked. Below it the **Assistant**. | Click something in the Scene panel, then look right. |
| Bottom | Tabs such as **Scripts (Lua)**, **Performance**, **Problems** and **Output**: messages from the game. | Click **Problems**. |
| Top | The menus **File**, **Edit**, **View**, **Run**, **Help**, a **Play** button and a search box. | Open **View**. |

![The View menu open, with Show Project Files](lessons-media/lesson0-b44-view-menu.jpg)
*The **View** menu (build 44): **Show Scene Tree**, **Show Project Files**, ... and **Panels** for every other panel*

> [!TIP]
> Lost? Press ++ctrl+p++ and type what you want ("manual", "play", "export"). The box at the top of the window
> does the same.

Next: [Lesson 0b: a floor, a cube and a ball](lesson-0b-shapes-and-physics.md).
