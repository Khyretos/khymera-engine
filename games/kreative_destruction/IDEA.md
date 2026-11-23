# Kreative Destruction: the idea

> "This city needs to be rebuilt." You are the new guy on a demolition crew.
> Tear houses down, carry the pieces to the skip, get paid. Spend the money on
> better tools, spend your level-up points on strength, speed and stamina, and
> keep going until one swing of your super sledgehammer flattens a house.
> Don't forget your helmet.

Source: Kees's voice notes VN44-46 (2026-11-21, `/mnt/project-files/research/voice-notes-2026-11-21-transcripts.md`)
and the ideas review (`research/weekend-ideas-2026-11-21.md` section 5). Task 224 in the main TASKS.md;
older notes on the same idea are task 191 (demolition incremental game).

## What the player does

1. Drive to a job (later; in the first version you start on the site).
2. Break the house: hammer, sledgehammer, saw, jackhammer, later C4, a wrecking ball and absurd tools.
3. Pick up the pieces and bring them to the skip (by hand, later by wheelbarrow and truck).
4. Get paid per piece: by material and size. **Bigger pieces pay more** (they can be reused: the
   recycling idea). Dust pays nothing.
5. Earn XP for everything you break and deliver. Every level gives 3 points for strength, speed and
   stamina, up to level 100.
6. Buy new tools at the base's computer. Some houses need a tool you don't have yet (a steel frame
   needs a saw or a cutter).

## Why it is fun (what Kees asked for)

- **Weak to superhero.** You start realistic and slow (a claw hammer, small pieces). At the top you
  zoom through town, lift a whole wall and punch through houses. The physics go goofy on purpose.
- **Chaos and goofiness.** No health, nothing bad happens. Hit your friends with the sledgehammer and
  they fly into a wall as a ragdoll, then get up.
- **You stay useful.** Carrying by hand at max strength is faster than the truck; vehicles never make
  the player pointless.
- **Discovery.** Vaults hidden in houses hold cash: jackhammer or laser-sword your way in.
- **A tech demo that tests the engine's limits**: destruction, material library, FEMFX, procedural
  animation, physics, crowds of debris, networking.

## Modes and players (later, not the first version)

- Story mode (the foreman's tutorial, then the town map with houses by difficulty), creative mode
  (everything you unlocked in story, free play in a generated town).
- Solo, split screen (2-4), online; profiles per person ("Bob the Constructor", "Sarah the Destroyer");
  character customisation.
- 5 to 10 hours to max level.

## Make a game like this

Start from this game: copy it (`tools/new_game`), keep the parts you like and change the rules in
`scripts/` or `src/`. `README.md` says which file does what; `docs/SPEC.md` is the whole design.
