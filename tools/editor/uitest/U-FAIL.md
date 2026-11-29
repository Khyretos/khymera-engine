# U-FAIL: manual or editor steps that failed when followed literally

One line each, tagged [manual text wrong] or [editor bug].

- [manual text wrong] lesson-0..3: the pictures **[picture N]** are said to be in docs/manual/lessons-media/, which does not exist.

## Replay 2026-11-24 21:33

- [editor bug] lesson 0, Open a project, 1: "In the list, click climb_race" cannot be done as written: Missing: no control called 'climb_race' on screen
- [editor bug] lesson 0, Open a project, 2: "Double-click climb_race. The game starts with the editor around it" cannot be done as written: Missing: no control called 'climb_race' on screen
- [editor bug] lesson 0, Parts, side bar: "Click Files to see your game's folder" cannot be done as written: Missing: no control called 'Files' on screen
- [editor bug] lesson 1, Make the game, 1: "Open the Projects page: File > Projects" cannot be done as written: Missing: no control called 'Projects' on screen
- [editor bug] lesson 1, Make the game, 3a: "Type a name: my_first" cannot be done as written: Missing: no control called 'Name' on screen
- [editor bug] lesson 1, Make the game, 3b: "Click Make" cannot be done as written: Missing: no control called 'Make' on screen
- [editor bug] lesson 1, Make the game, 4: "The new game is picked in the list" cannot be done as written: Missing: my_first is not in the list
- [editor bug] lesson 1, Put a character in, 1: "Double-click my_first. The editor opens on it" cannot be done as written: Missing: no control called 'my_first' on screen
- [editor bug] lesson 1, Play, 2: "Press F2 to come back, Ctrl+S to save" cannot be done as written: UiError: no key named 'ctrl'
- [manual text wrong] lesson 2, plan, 3: "Procedural view > Wave Function Collapse > Make" cannot be done as written: Missing: no control called 'Make' on screen
- [manual text wrong] lesson 2, plan, 4: "2D tab: paint tool" cannot be done as written: Missing: no control called '2D' on screen
- [editor bug] lesson 3, 1: "Save: Ctrl+S" cannot be done as written: UiError: no key named 'ctrl'
- [editor bug] lesson 3, 3 Version: "Version: the Export window has it" cannot be done as written: Missing: no 'Version' in the Export window
- [editor bug] lesson 3, 3 For: "For: the Export window has it" cannot be done as written: Missing: no 'For' in the Export window
- [manual text wrong] lesson 3, 4: "Tick Include assets" cannot be done as written: Missing: no control called 'Include assets' on screen
- [editor bug] lesson 3, 5: "Click Export. Wait for Ready:" cannot be done as written: Missing: no control called 'Export' on screen
- [editor bug] lesson 3, 6: "Click Show it" cannot be done as written: Missing: no control called 'Show it' on screen

## Export dialog (screenshot 2026-11-24 21:44)

- [editor bug] lesson 3, File > Export Game: the window says "No project is built yet: build one (./khy build <name>), then export it." A beginner must never need a terminal; the editor thread is adding build-on-Export. Picture: showcase/editor/uitest-lessons3/004-lesson3-05-FAILED.png (the my_first game made by lesson 1 is "Not built yet" too).
