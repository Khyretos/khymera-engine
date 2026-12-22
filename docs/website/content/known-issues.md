---
title: Known issues
description: What can go wrong in Khymera Engine v0.1.0-alpha.1, and how to avoid it.
---
What can go wrong in version v0.1.0-alpha.1, and how to avoid it.

## The editor

The faults that lost work in earlier test builds are fixed. This is still an alpha: save often, and keep your project in
Git or make a copy of the folder now and then.

- If a panel closes by itself and the status bar says why, your other work is still there: save it, and open the panel
  again from the View menu.
- A project whose own Git settings start another program is refused by Source Control. If the setting is yours, move it to
  your own settings with `git config --global`.

## Games

- The Windows and Linux downloads don't work with screen readers yet.
- Very big heaps of loose pieces cost a lot of time per frame.
- Split screen: the other player sees a stiff face and the standard body shape, and hair can vanish close by.
- Playing an animation backwards bends the pose wrongly.
- Generated dungeon: taking the treasure in a hidden room ends the whole dungeon.
- Dungeon demo online with the sparring partner: a friend who loses can't fight any more. Leaving and joining again helps.
- A server doesn't use a saved player, world or leaderboard with a fault in it. It keeps what was in there and says so
  in its log: repair it and start the server again.

## Safety

Every safety fault we know of that could run someone else's program or reach your files is fixed in this version. It is still
an alpha that few people have tested, so open projects only from people you trust, and be careful with a public server for
strangers.
