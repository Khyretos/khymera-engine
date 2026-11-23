# 04. Crates, carrying, the pad, the computer and units

## Scale (Kees: two stacked crates are as tall as a player)
Player height 1.8 m, so one **crate = 0.9 m cube**. One crate is waist high; two stacked equal a player. All crate art, pad cells and doors follow this.

## Crate tiers

| Tier | Colour | Meaning | Share of drops (guess) | Notes |
|---|---|---|---|---|
| Common | red | the standard unit of currency | ~80% | |
| Rare | blue | +quality, unlocks mid items | ~15% | |
| Epic | purple | +more quality, unlocks big items | ~4% | |
| Legendary | gold | unique item or super unit | ~1% | announced to everyone: beacon, sound, map ping |

Tier sets the **quality multiplier** of whatever the crate pays for (damage, fire rate, hit points, speed) and the **minimum tier** an item needs. Quantity is the cost. A super character is built from only rare crates (Kees); a ninja or cyborg is a variant unlocked by a mix.

## Drop rules
- Crates fall by parachute onto a zone. The drop timer is data; a zone only drops when it has fewer live crates than its **cap**.
- Caps (guess): centre 12, side 4, secret 1-2. This stops the map filling up (Kees).
- A crate that nobody touches for a long time is not removed (the cap is enough), but loose crates in the open can be shot, exploded or slapped away.
- Optional later: slightly more rare crates for the team that is behind. Off at first.

## Carrying
| State | Speed | Notes |
|---|---|---|
| Nothing | 100% | |
| 1 crate | ~85% (starts at the regular walking speed per Kees, tunable) | arms hold it in front; a slap needs both hands, so you throw or drop the crate first |
| 2 crates (double) | ~60% | stacked in front; cannot sprint, cannot jump high |
| Wagon (4 crates) | ~65% pulling | see below |
| More than 2 | not carriable | push (slowly) or use the wagon |

Hitting or slapping a carrier makes them drop what they carry. That is the heart of the raid and steal mechanic.

### Juggling (advanced, discoverable)
Throw one crate up, catch it, keep it going. With two small crates you can toss and catch them in a rhythm; done well you carry two crates at close to one-crate speed. It is a skill mechanic that people find and teach each other. Build it last (needs good arm control from the powered ragdoll). Until then, two crates = double carry.

## The wagon
- A small cart, built (or ordered at the computer) like an item, parked at the vehicle bay.
- Holds 4 crates. Pull it by a handle; physically jointed (rigid-body constraint) so it can tip over on slopes and bump into things.
- **Only the owner can pull it** (Kees). Other players can still kill the owner and take the crates, but not the wagon.
- A wagon with crates slows the owner (~65%); on road it rolls better.
- Valheim-style cart feel, with the goofy added: wheels can come off in explosions.

## The build pad
- A frame of **2 x 2 x 2** cells (8 slots) on the ground inside the base, sized for 0.9 m crates (about 1.8 m cube). Default 8; the data table lets a game ask for a bigger pad later (3x3x2 = 18) because items are not limited to the PS1 grid.
- Crates are loose physics bodies you drop or throw into the pad volume; no special slots are needed. The pad counts crates inside its volume and sums their tiers. Crates may be stacked loosely; if they topple off the pad they do not count.
- **Why a physical pad and not an inventory:** the crates on the pad can be exploded, slapped off or ninja-looted once the walls are down. The risk is the point (Kees).
- While an order is in progress (1-2 s) the pad is locked and the crates glow.

## The computer
- A terminal beside the pad. Interact (task 208 prompt "E Use computer") opens a menu in the world, not a full-screen takeover.
- The menu shows all items grouped into tabs: **Tools and melee**, **Guns**, **Heavy and explosives**, **Units**, **Vehicles**, **Extras**. Each card shows cost (crates), minimum tier, a person/structure icon pair (see 05), a short blurb. Items you cannot afford with what is on the pad are greyed out and say why ("needs 2 more crates" or "needs a purple crate").
- Confirm builds it: the crates are consumed, the item appears on the pad. Cancel leaves the crates.
- Item catalogue is **data** (one JSON/Lua table per biome kit). The first release ships about 12-16 items, not hundreds. More items are a data change.
- Tools cost one crate (from Kees's note: bat, sledgehammer, stone for 1 block). A sledgehammer is the cheap, slow way to open a wall; explosives are the fast, expensive way.
- **The pad and computer never go offline before the match ends** (Kees): they are separate from the base so a team that is losing can still come back. At 90% base demolished the match ends anyway. Crates on the pad are *not* safe once the wall is down: **enemies may steal them** (Kees confirmed).
- The pad and computer themselves take no structural damage in v1 (only the crates and builds on the pad are vulnerable), to avoid griefing the comeback.

## Build moment (no camera takeover)
When the order is confirmed: the crates fold into one glowing cube, a short rattle, a puff, and the item pops out, with the sound from the real sound library. For a unit: the cube bursts open and the new character tumbles out as a ragdoll and gets up with the procedural get-up (the engine already has that in the powered ragdoll work). Everything plays at the pad, the camera stays where it is, a 1.5 s animation at most.

## Units (buddies)
- A **unit** costs 2 crates stacked (Kees: "two crates make a character", and they are the same height as the player). Quality follows the tier mix.
- Types (own names, not the originals): **Hand** (red x2, default worker), **Heavy** (blue, tanky), **Ninja** (purple, fast and strong slaps), **Cyborg** (mixed, tough and slow, carries heavy gear), **Super** (only rare crates: buffed). The exact list is a data table, balance later.
- Units are AI-controlled unless the player has switched to them, with simple orders from the owner (a radial or d-pad menu):
  - **Collect:** fetch crates from a zone to the pad (the safe default).
  - **Guard:** stay near the base or the owner.
  - **Attack:** go for the enemy gate or a marked wall.
  - **Follow:** stay near the owner.
- Cap: **4 characters per team including the player** (Kees: 4 max; tunable `unit.cap`), so a four-team match has 16 characters and AI cost and the network stay bounded.
- **Switching:** a button cycles the player through their team's characters. Camera, HUD and input move to the new body; the old body keeps its last order under AI.
- Units drop what they carry when slapped, like players. They do not build on the pad by themselves in the first version (orders in the computer menu are for players); this can come later (the original allowed it).
