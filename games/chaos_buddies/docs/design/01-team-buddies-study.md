# 01. Team Buddies study (what it was, what we take)

Source quality: the three saved pages are encyclopedia level. Grokipedia is machine-written and has small errors; where pages disagree (for example how many crates stacked upward make a unit) I note it. For exact recipe lists we need the manual or a long play video. Kees offered documents; asking for the manual scan is the single best research step left.

## The original in one paragraph
Team Buddies (Psygnosis Camden, PlayStation, September 2000) mixes a third-person shooter with real-time strategy and Worms-style humour. Crates fall from the sky. You carry or push them onto your base's stacking pad, and what you built pops out when you break the stacked crate open. You then fight with it. Up to four teams, split screen with a multitap, plus a 64-mission campaign over eight themed worlds against AI "Baddies".

## Core loop (original)
1. Crates drop from the sky on the map: a small drop area at each base and a large one in the middle. Most are yellow with red edges.
2. Buddies pick up, push or kick crates and take them to the team's **stacking pad**, a 2x2x2 grid.
3. The *shape* of the stack decides the result when you break the finished crate open:
   - 1 crate: light weapon.
   - 4 crates side by side (one layer): heavy weapon.
   - crates stacked straight up: new team members (up to three extra; one source says four).
   - full pad (8): a vehicle.
   - the world you play in decides which toys exist (each of the eight worlds has its own set).
4. A blue-edged crate added to the stack upgrades the result (fire rate, range, hit points). Rare grey "mega crates" drop on some maps and hold something the area does not normally have.
5. Break crates open for ammo or health, shoot trees and rocks for power-ups (shield, gun frenzy).
6. Fight. Most vehicles carry two crates, larger ones three, so crates can be moved faster and stolen.
7. Each team has a **base building**. If it is destroyed the stacking pad stops working: no new weapons, no new buddies. Destroying the enemy base is the top priority in the main mode. A fast unit can steal a weapon from an enemy pad while it opens.

## Unit control (original)
One buddy is human controlled at a time; the player switches between buddies. The others follow orders on the shoulder buttons (attack, build on the pad, guard). The AI buddies fetch crates by themselves unless told otherwise. Seven buddy types: regular, commando, medic, super, karate, stealth, cyborg.

## Modes (original)
Deathmatch (last team standing, optional "ghost" revival), Domination (touch points, 5 seconds of holding scores), Capture (steal animals from the enemy pen, 10 points), Bomball (carry an explosive ball to the enemy goal; timer starts when thrown). Fairness comes from shared crate drops in neutral zones and respawn timers.

## What the design got right (keep the idea)
- **The crate is the economy and the interface.** No menus, no money: a physical thing you carry, steal and defend.
- **The pad makes a team build and fight in one place**, so the base is the heart of the match.
- **Shape and quantity decide the result**: easy to learn, deep when you chain choices.
- **Crates are carried goods**, so every carrier is a target. Risk and reward in one object.
- **Destructible base as the loss condition** gives a clear goal that is not "kill count".
- **Slapping/kicking and goofy physics** make a party game readable to watch.

## What it got wrong or limited (we change)
- PS1 limits: small item list (a few weapons per world), 3x3x3 crates were cut, simple AI.
- Spawn pressure: a base with an open pad can be camped and a pad can be raided.
- Control switching between many buddies is fiddly (and hard for online).
- Strictly one tool per crate shape; a 2000 era recipe grid is a menu in disguise.

## Chaos Buddies vs Team Buddies

| Topic | Team Buddies | Chaos Buddies (Kees) |
|---|---|---|
| Characters | pill-shaped buddies, floating limbs | proper procedural bodies; the goofiness comes from physics (powered ragdolls), not from the shape |
| Maps | 64 hand-made missions | generated each match: biome, size class, bases in corners |
| Build | stack *shape* picks the toy | stack *count and tier* is a budget, a computer at the pad lists everything you can afford |
| Base | building you defend | walled base that protects the build area until the walls are blown up |
| Win | destroy enemy base (one of several modes) | **Demolition**: 90% of the enemy structure gone, measured against the original |
| Damage | everything hurts everything | each weapon is anti-person, anti-structure or both; explosives mostly do not kill people |
| Slap | kick/slap | charged slap that ragdolls the target away from you |
| Transport | vehicles carry 2-3 crates | wagon (4 crates, owner only), vehicles by map size |
| Players | split screen, no online | local split screen and online |
| Look | low-poly PS1 | our own style (Synty assets, real sounds) |

Names, the "Buddy" wording and the pill characters stay with the original. "Chaos Buddies" as a title is Kees's call (see open questions).

## Things we still do not know (ask Kees for the manual or a video)
- The exact recipe list per world.
- How the 2x2x2 pad detects a "finished" stack and what breaks it open.
- Crate drop rates and caps.
- Per-weapon damage numbers. We do not need them; our matrix is our own.

## The spirit of the game (from the playthrough videos, added 2026-11-21)
I sampled two playthrough videos (Battle Hill, Quarrelsome Quarry) as contact sheets; the 1.5 GB documentary is too large for this session to read, so nothing below comes from it. What I saw:
- **A toy box, not a war.** Bright primary colours, chunky terraced land, round trees, striped tents, mission briefings written as jokes. Every fight reads as slapstick. Our tone target: cheerful chaos, never grim.
- **A high, readable camera.** The view is raised and angled so you see your pad, your crate and the enemy at once. That readability is why the game worked as split-screen party play. Our camera modes (close, mid, far, over-the-shoulder aim) must keep the same promise: you always see your body and what you are carrying.
- **The pad is a floor tile.** A flat blue grid with arrows; you push or place crates on it and the shape appears. It is physical and visible from far away. Ours keeps that: a clear, glowing frame on the ground.
- **The crate is a small cube you carry in front of you.** Simple to read from any angle. A carried crate is a visible reward and a visible target.
- **The HUD is tiny:** health, ammo, a timer, a round radar, an icon for your current toy. Nothing else. We keep the HUD minimal too (demolition % gauge, health, carried item, timer).
- **Bases are boxes with a keyhole**: a chunky building you can recognise from a distance, which makes "destroy that" obvious. Our walled base must be just as recognisable (team colour, a tall tower).
- **Chaos is visible:** explosions throw bodies, debris and crates; the screen is busy but the characters stay legible.

**What made it unique, in one line each:** (1) crates are both money and ammunition, (2) you build in the middle of the fight, (3) the whole game is playable by anyone in 30 seconds, (4) it is funny when it goes wrong.
**Our spin (Kees):** modern destruction, procedural animation and ragdolls, generated maps, bigger item choice, and a protected base that you must break into.
