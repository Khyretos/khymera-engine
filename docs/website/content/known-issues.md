---
title: Known issues
description: What can go wrong in Khymera Engine v0.1.0-alpha.1, and how to avoid it.
---
What can go wrong in version v0.1.0-alpha.1, and how to avoid it. Fixes for nearly everything below are written and
follow in the next version.

## The editor: how not to lose work

Save often, and keep your project in Git or make a copy of the folder now and then.

| What can happen | How to avoid it |
|---|---|
| You close the window while the game plays from the editor: it closes at once, also with unsaved changes. | Save before you press Play, or go back to the editor (F2) before you close. |
| Your game switches to another scene during Play: things you placed but didn't save are gone or end up in the other scene. | Save before you press Play. |
| Level panel: you open another level, press Ctrl+Z and save. The old level is written into the other level's file. The same after New: the empty level is saved over the old one. | After Open or New, look at the name box before you save. |
| Ctrl+S says "Saved", but the town layout, 2D, city, World and material panels aren't in it. | Use the Save button in the panel itself. |
| You change a thing in the Inspector, delete it, and press Ctrl+Z twice: it comes back invisible, with its size and place lost. | Press Ctrl+Z only once. If it happened: close without saving. |
| Terrain panel: you change a land setting or press Make again. Brush strokes that aren't saved are gone. | Press Save terrain first. |
| Lighting panel: you save with Before on. The old mood is saved. | Switch Before off before you save. |
| Making a new sound or saving a mood as new can write over an earlier one with the same name. | Give each one its own name. |
| Dependencies, Node Graph and Table windows: opening another file drops unsaved changes without a question. | Save first. |
| Closing a code tab with Save and close, while the file can't be written: the text is gone. | Check that the file isn't read-only. |
| After renaming or deleting a file that is open in a code tab, saving the tab makes the old file again. | Close the tab first. |
| A save says "no such timeline" or "no such prefab": from then on clip and cloth changes aren't saved either. | Start the editor again. |
| Zones and Wires have no undo. Ctrl+Z takes back something else. | Save before you delete one. |
| Delete in the Node Graph, Dependencies, Game process or Timeline panel also deletes the thing that is still picked in the scene. | Click on empty space in the scene first, so nothing is picked. Ctrl+Z in the scene brings it back. |
| Cut with several things picked keeps only one of them for Paste. | Ctrl+Z brings them all back. Cut them one at a time. |
| You switch Git branch with unsaved changes: the next save writes the old scene into the new branch. | Save and commit first, and open the project again after the switch. |
| World panel: after its script ran again, a save loses pins, layers and forced cells. | Open the project again before you save. |
| A typing mistake in zones.json, or in the saved cloth, hair or clip edits: the next save drops what was in the file. | Repair the file before you save in the editor. |
| The disk is full: a save can leave an empty file. | Keep some space free. |

## The editor can stop

- Dragging a model onto an empty level in the Level panel's Top, Front or Side view closes the editor. Save before you drag one in.
- Deleting a moving body or a car that hangs on a joint can close it. Save first.
- Adding, moving or removing layers in the Effects panel, or changing a number in the Sound Graph, can close it. Save first.
- Changes under Interactions or Physics can't always be undone, and removing the last one can close it.
- One wrong value in a small project file, or a code file that isn't plain UTF-8 text, can make the editor go away while the game keeps running. Repair or remove that file and start again.

## Games

- Very big heaps of loose pieces: some can sink through the floor. With far too many at once the game can stop.
- Split screen: the other player sees a stiff face and the standard body shape, and hair can vanish close by.
- Playing an animation backwards bends the pose wrongly.
- Generated dungeon: taking the treasure in a hidden room ends the whole dungeon.
- Dungeon demo online with the sparring partner: a friend who loses can't fight any more. Leaving and joining again helps.
- A server that has run for 49 days without a restart: players stop moving. Restart it now and then.
- A server doesn't keep leaderboards or worlds from a file with a typing mistake in it. Keep a copy.
- The Windows download doesn't work with screen readers such as Narrator and NVDA yet.

## Safety

This is a test version. Open only projects from people you trust, and don't use it yet for a public server with strangers.
More safety fixes follow.
