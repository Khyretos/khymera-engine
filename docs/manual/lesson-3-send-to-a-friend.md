# Lesson 3: bake your game and send it to a friend

> [!NOTE]
> This is the old page. The current one, written from the Export window as it is now, is [Lesson 6: send your game to a friend](lesson-6-send-to-a-friend.md).

> [!WARNING]
> **[theory]** Not finished, no pictures yet. With nothing built, File > **Export Game** opens a window that only says
> *No project is built yet: build one (./kke build <name>), then export it.* So a beginner cannot get past it by
> clicking (gap G9). The steps below are the plan and were not clicked.

You will: pack your game into a folder, with its art inside, and send it. Time: 10 minutes.

1. Save: ++ctrl+s++.
2. File > **Export Game**.
3. **Game**: pick yours. **Version**: leave `1.0`. **For**: pick **This PC** or **Windows (.exe)**.
4. Tick **Include assets** so the pictures and sounds go with the game.

> [!WARNING]
> The **Include assets** box is not in the window yet ([gap G3](../lessons/EDITOR-GAPS.md)). Today the export takes the
> game's own `assets/` folder. Free art (like Kenney's CC0 packs) goes in; paid packs never do.

5. Click **Export**. Wait for **Ready:**.
6. Click **Show it**. You see a folder and a `.zip` or `.tar.gz`.
7. Send the archive. Your friend unpacks it and double-clicks `<game>.bat` on Windows, or the game file on Linux.
   Windows and Android need Docker once (see [baking](../BAKING.md)).
