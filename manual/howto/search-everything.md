# Find anything: Search Everything

One search box finds anything in the editor and the game: a command, a setting or a control in any panel, a thing in
the scene, a file, a Lua function, a cookbook recipe or a page of this manual. Letters in order are enough: "tml"
finds Timeline.

## 1. Open it and type

1. Click the big box at the top ("Search *your game* and the editor"), or press ++ctrl+p++, or press ++shift++ twice
   (outside a text field).
2. Type part of a name. The hits come in groups, the group with the best hit first.
3. Use ++up++ and ++down++ to pick, ++enter++ to go, ++esc++ to close.

```figure
src: ../media/howto/search-everything.jpg
caption: "spawn" finds a manual page, five Lua functions and a setting in the World Blueprint panel.
alt: The editor's search box open with the word spawn; results grouped as Manual, Lua API and Settings and controls.
1 @ 37,4.4: Type here. `>` first searches commands only (the same as ++ctrl+shift+p++).
2 @ 37.7,7: **Manual**: a page or a heading of this manual; it opens in your web browser at that heading.
3 @ 42.5,13.8: **Lua API**: every function, table and hook; picking one opens the Docs panel on it.
4 @ 39.8,23.7: **Settings and controls**: any panel's field, button or tool. Picking one opens the panel and outlines it in orange.
5 @ 11.6,9.4: The **Search** side bar is the same search, with more hits per group.
```

## 2. What each group finds

| Group | Finds | Picking one |
|---|---|---|
| Commands | every view, panel, tool and menu action | runs it |
| Settings and controls | every editor setting, and every named section, field, button and tool of every panel (about 500) | opens the panel, scrolls to it and outlines it in orange for two seconds |
| Scene | what the game is made of right now: models, lights, bodies, sounds | picks it; the inspector shows it |
| Files | every file of the game's folder, any depth | opens it the way its kind opens (Code view, Node Graph, model) |
| Lua API | every Lua function, table and hook | the Docs panel on it |
| Cookbook | every recipe | its script in the Code view |
| Manual | every manual page and every heading in it | the page in the web browser, at that heading |

> [!TIP]
> A word that is only in a control's tooltip still finds it, ranked last. Searching for what a thing *does* ("zoom",
> "undo", "fog") often finds it faster than its name.

## Read more

- [The editor: Search everything](../../EDITOR.md#search-everything-158-40i): how the list of controls is made and kept up to date.
- [Use the manual](use-the-manual.md): the manual's own search, and searching from the command line.
