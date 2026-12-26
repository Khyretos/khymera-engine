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
- Recording a film slows the game down a lot while it records.
- On a PC without a graphics driver the games say so and stop. A few of them crash while they close.
- Playing an animation backwards bends the pose wrongly.
- Generated dungeon: taking the treasure in a hidden room ends the whole dungeon.
- Dungeon demo online with the sparring partner: a friend who loses can't fight any more. Leaving and joining again helps.
- Chaos Buddies online: a bazooka rocket aimed at a friend's body flies through them. One that lands at their feet does hurt.
- Chaos Buddies online: after a slap your friend sees you with both arms stretched out for two to three seconds. In the lobby
- Joining a Chaos Buddies match that is already running can fail, or drop you after about half a minute into a match of your own. We saw this on a slow PC. Starting together from the lobby works.
  one of the waiting figures can stand inside your friend.
- Chaos Buddies: the meteor hammer's ball mostly stops half a metre in front of you.
- Chaos Buddies on Ultra with ray-traced shadows: earlier test versions could make the graphics card stop. The repair held in a 30-minute test, but the cause isn't proven yet. Save your other work first, or play on High, which leaves these shadows off.
- Party, Red Light, Green Light: at the start of the first round the camera is inside the wall and the screen is brown. Move
  the right stick once.
- Sea demo: moving the camera up can put it under water, and it stays there. Restart
  the demo to get it back.
- Biomes demo: the picture stops for about a second when you change to another biome.
- Duel: in a corner of the ring the camera can look straight down, and a fallen fighter can lie partly outside the picture.
- Racing: it turns to night while you choose a car. Start the race soon, or the cars are hard to see.
- Sandbox: it opens with an empty floor when you have no asset packs. Press Build and pick a folder with your own models.
- Flying demo: in the cockpit camera the plane made of boxes hides most of the view. Use one of the other cameras.
- Destruction: in a big heap of rubble the pieces keep moving a tiny bit and never come to rest, so the game stays slower than
  it has to be.
- A server doesn't use a saved player, world or leaderboard with a fault in it. It keeps what was in there and says so
  in its log: repair it and start the server again.

## Safety

Every way we know of for a stranger to run code, or to read or overwrite your files, is closed. A file made on purpose to do
harm can still close the program. It is still an alpha that few people have tested, so open projects only from people you
trust, and be careful with a public server for strangers.
