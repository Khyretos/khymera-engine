![game-design-1.svg](images/game-design-1.svg)

Game design document · codename Kreative Destruction

# Wisdom Not For Sale

Tear down a meteorite-struck town, tool by tool, until the stone gives you powers.

“Wisdom is not for sale, so you need to figure things out on your own.”The foreman's line. Dev's stepdad's saying: wisdom = experience, not being smart.

## 1Story timeline

Tutorial house, a whole town, one hard building, the rock, then generated playgrounds. Progress is never tied to a mission.

a · Tutorial

### The wooden house and the shed

- A meteorite already wrecked the house next to your first job.
- **Contractor:** welcome box: basic hammer + magnet. Claw hammer = first \$10 buy.
- **Foreman** (break container): shows menus, gives the notebook, sends you to the shed first.
- Asked about the house: "Some meteorite hit, not our job to ask."
- Leaving line: the wisdom quote.

b · The town

### The whole town is the job

- An abandoned town of houses, to be rebuilt. No single jobs: just have at it.
- Place your base where you start, even in the street.
- A tracker: "90% of this town done".
- A computer calls out vehicles: wheelbarrow, boom lift, more.
- Keep buying and upgrading tools.

c · Emergency job

### Your first building

- Picked from the main menu once the town is done.
- One building, site ready, skips right in front.
- Harder by nature: you need bigger tools.
- Third underground floor: an abandoned lab.
- "People started going crazy."

d · The rock

### Powers

- The rock at the lab's centre.
- Touch it: flashy power-up, super trees unlocked.
- Now the building goes easy. Finish 90% of it.
- Player ~ level 30-40.

e · Playgrounds

### Generated towns and cities

- Pick a job: low (a few houses), medium (a town with some buildings), high (a whole city).
- Made by the procedural generators.
- 90% done = finished.
- Save and continue, or cancel any time. Progress is never lost.

## 2Progression curve

XP per level climbs to level 50, then goes flat. No endless grind.

![game-design-2.svg](images/game-design-2.svg)

**1,581**XP at level 10

**8,215**XP at level 30

**17,677**XP, every level from 50 on

**362,415**cumulative XP to reach level 50

Formula: xpForLevel(n) = floor(50 × n^(1.5)) up to 50; after that always xpForLevel(50). Level 100 costs only about 50 levels x 17,677 more XP than level 50.

## 3Tool tiers Proposal, for you to change

Five separate trees: a basic tool never turns into a power tool. Every tool has 3 levels, bought for a few dollars. Each level makes the same job faster and less tedious.

BASIC TOOLSby hand, from day 1

POWER TOOLStheir own tree

VEHICLESdrive them, steer the arm

SUPER TOOLSafter the stone

SUPERPOWERSsection 4

*1***Basic hammer**Start. You see the nails but cannot pull them.*start*

*2***Claw hammer**Pull nails: hold to charge each one.*\$10*

*3***Claw Lv2**Charge is twice as fast.*\$25*

*4***Claw Lv3**No charge: one click, nail out.*\$60*

![game-design-3.svg](images/game-design-3.svg)

**Magnet** (starter, passive, never in your hands). Nails and small metal that fall inside the radius fly to it.

3.4 / 5.0 kg. Each nail has its own weight. Full: empty it at the skip. Steel pays more than wood.

### BASIC TOOLS

by hand

#### Hammer to clawstart*start*

Woodwork, then nails

*1*

**Basic hammer**Smash wood; nails stay in

start

*2*

**Claw hammer**Pull nails, hold to charge

+ \$10

*3*

**Claw Lv2**Charge 2x faster

+ \$25

*4*

**Claw Lv3**One click per nail

+ \$60

#### Magnetpassive*start*

Catches fallen nails and metal

*1*

**Magnet**5 kg, small radius

start

*2*

**Strong magnet**8 kg, wider radius

+ \$15

*3*

**Big magnet**12 kg, empties itself at the skip

+ \$40

#### Site vacuum*\$40*

Splinters and dust

*1*

**Vacuum**Visible vortex, 10 kg bag

\$40

*2*

**Long nozzle**Reaches further, 20 kg

+ \$20

*3*

**Big bag**30 kg bag

+ \$50

#### Crowbar*\$30*

Pry whole boards, doors, frames, sheets off

*1*

**Crowbar**Pries a whole plank, nails and all

\$30

*2*

**Long bar**Doors and window frames

+ \$20

*3*

**Pro bar**Floorboards and big sheets pop in one pull

+ \$50

#### Sledgehammer*\$80*

Brick and block walls

*1*

**Sledge**Slow heavy swing

\$80

*2*

**Power hit**Charged hit breaks a block at once

+ \$40

*3*

**Wide head**Bigger hit area

+ \$100

### POWER TOOLS

own tree

#### Impact driver*\$120*

Screws out, roofs apart

*1*

**Driver**One screw at a time

\$120

*2*

**Torque+**2x faster

+ \$60

*3*

**Auto-feed**Whole panel at once

+ \$150

#### Angle grinder*\$250*

Steel beams, lintels, pipes

*1*

**Grinder**Thin steel, slow

\$250

*2*

**Bigger disc**Thicker steel

+ \$120

*3*

**Pro disc**Beams in one pass

+ \$300

#### Floor breaker*\$500*

Concrete floors and slabs, on the ground

*1*

**Breaker**Strong kick

\$500

*2*

**Damped**Less kick, faster

+ \$250

*3*

**Pro**Wide strip per pass

+ \$600

#### Hand jackhammer*\$350*

Walls and columns, held like a gun

*1*

**Jackhammer**Short bursts

\$350

*2*

**Steady**Longer bursts

+ \$180

*3*

**Pro**Bigger chunks

+ \$450

### VEHICLES

called from the computer, driven and steered

#### Boom lift*\$800*

Reach roofs and upper floors

*1*

**Boom lift**Basket up and down

\$800

*2*

**Long boom**Higher, further out

+ \$300

*3*

**Swing arm**Rotates and reaches round corners

+ \$800

#### Road roller*\$2,000*

Flatten a wooden house

*1*

**Roller**Crushes sheds and walls

\$2,000

*2*

**Heavy drum**Whole wooden house

+ \$800

*3*

**Vibro drum**Shakes brick apart too

+ \$2,000

#### Skid loader*\$1,500*

Shove rubble to the skip

*1*

**Loader**Small bucket

\$1,500

*2*

**Big bucket**More per trip

+ \$600

*3*

**Tipper**Dumps straight in the skip

+ \$1,500

#### Excavator*\$3,000*

Tear a house down; arm you steer

*1*

**Excavator**Bucket arm

\$3,000

*2*

**Drill head**Breaks concrete

+ \$1,200

*3*

**Shear head**Cuts steel too

+ \$3,000

### SUPER TOOLS

after the stone

#### Stone hammer*\$5,000*

Walls fall in one hit

*1*

**Stone hammer**Shock ring

\$5,000

*2*

**Charged**Ring spreads further

+ \$2,500

*3*

**Quake**Whole room shakes apart

+ \$6,000

#### Gravity glove*\$6,000*

Pull a wall off its frame

*1*

**Glove**Pulls one panel

\$6,000

*2*

**Strong pull**Pulls a wall

+ \$3,000

*3*

**Fling**Throws it to the skip

+ \$7,000

**Separate trees.** Basic tools stay useful; power tools are new tools, not upgrades.

**Levels remove tedium.** Charge, then faster, then one click.

**Everything has a purpose.** Crowbar for whole pieces, sledge for brick, vehicles for big jobs. Some tools you outgrow; some you always need.

## 4Superpower trees Proposal

Unlocked at level 30 by the stone. 3 nodes in a line, then a fork. Each tree is its own.

**Powers level up by using them, never with money** (Kees 16:08). Each power earns its own power XP when it's used well: debris lifted, parts broken, distance carried. Money and the shop don't touch them.

### SPIRIT

Own tool: the spirit itself, running several tools at once.

![game-design-4.svg](images/game-design-4.svg)

### SUPER STRENGTH

Own tool: power fists. Fast punches, or charge one giant impact.

![game-design-5.svg](images/game-design-5.svg)

### TELEKINESIS

Own tool: an energy blade (generic name). Steer it, throw it, cut steel like butter.

![game-design-6.svg](images/game-design-6.svg)

**One character, one branch** (Kees 17:07). At level 30 a character picks Spirit, Super strength or Telekinesis for good, and gets that branch's own tool. Want another branch? Level another character: a new playthrough with new powers. Friends with different branches mix in co-op. A character that has done the tutorial once can skip it and start in the first town.

**One tree does not overrule another.** Each tree has its own special: Spirit drops a road roller from the sky where you point; Super strength jumps high and power-lands in a crater; Telekinesis focuses on an area and blows it up.

**Performance first.** Destruction has to run on every device, phones included. PC comes first, but every system is built as efficiently as it can be.

## 5The loop

Every job feeds the next, bigger one.

![game-design-7.svg](images/game-design-7.svg)

**1**Take a job

**2**Break it

**3**Haul to the skip (magnet, vacuum)

**4**Get paid + XP

**5**Shop and upgrade

**6**Bigger jobs

## 6The town: drive, unload, co-op Kees 15:13

Your base sits at the recycling yard outside town: a reason to drive, and a quiet moment between jobs.

**The town**  
One job. Break it, load the pickup (wheelbarrow up a plank ramp into the bed, tip it).

about 1 min driveor 2 min sprint

**Recycling yard + base**  
The bins (wood, metal, rubble...), cash out, the shop computer, the garage computer that spawns vehicles.

1

**Break**Tools on the job

2

**Load**Barrow up a plank into the pickup bed

3

**Drive**To the yard, about a minute

4

**Unload**Into the right bins; tipper beds tilt up

5

**Cash out**Then shop or garage

**Co-op, at your own pace.** One player keeps breaking while another drives and unloads ("can you unload the truck, please?"). Progression is the host's: the host buys the tools, and there's one copy of each unless you buy more (four sledgehammers or four trucks if everyone wants one). Vehicles are spawned at the garage computer, the way No Man's Sky or Borderlands 2 do it, then driven to the job.

**Tier 1: tooling around**  
The basic tools by hand.

**Tier 2: vehicles and a plan**  
Trucks, tippers, the garage, a whole operation.

**Tier 3: ridiculous superpowers**  
Super strength sprints very fast, telekinesis floats like a magician (not flying), Spirit gets a mobility move (open).

## 7Your base is the recycling yard Kees 15:43 · level order is a proposal

You signed a waiver to take any job at any risk, so the yard is yours to run. About 10 upgrades.

**1**

One bin

sort by hand; 1 garage; 3 tool slots

**2**

Split bins

metal, wood, rubble: better pay

**3**

Garage 2

a second vehicle

**4**

Shed 6

6 tool slots

**5**

Tipper bay

semi tips into a bin with E

**6**

Garage 3

third vehicle

**7**

Shed 10

10 tool slots

**8**

Sorter

auto-sorts a tipped load

**9**

Garage 4

one vehicle per player

**10**

Full yard

sorter arms, max slots

### Trucks have a load limit; a full truck is a payout

**Pickup (start)**

about 500 kg. Unload piece by piece, or barrow down the ramp.

**Semi truck**

about 3 t. Press E to tip the whole bed into a bin.

**Auto sorter (yard upgrade)**Drive the truck in; it empties and sorts metal, wood and rubble by itself.

### Tools are physical things

They live in the tool shed. Grab them, put them in the truck, drive them to the job, bring back the ones you don't need ("can you get the jackhammer?"). Take everything if you play chaotically, or only what the job needs if you play organised. Up to 4 copies of a tool (one per player); everyone always has the magnet and the claw hammer.

Belt: claw hammerBelt: magnetBelt: small toolBelt: small toolBack: big tool 1Back: big tool 2+ wheelbarrow

About 5 to 6 items with you: small tools on the belt, and 2 big tools on your back (or they vanish: still to decide).

**Rhythm.** The action is destroying. The pauses are the drives to the yard and fetching tools.

**Never tedious (Kees 15:45).** No waiting anywhere: payouts are instant, with pings, and a bought tool appears in the shed straight away. The trips, loading and unloading must be fun in themselves, so the vehicles have to drive well. Realism or chaos is the player's choice. You start with nothing and end as a superpowered god who flattens anything with one click.

## 8Clean paths: every tree stands on its own Agreed by Kees, 6 Dec 16:08

Each tree only takes money or XP. None of them needs another tree to be upgraded. The green row is what you have at level 1, and the game can be played to the end on it, only slower.

#### You (XP, skills)

Level 1: carry small pieces, normal sprint

Strength, carry weight, stamina. XP rises to 50, then flat

#### Yard (base)

Level 1: one bin (sort by hand), 1 garage with the free pickup, a shed with one of every tool

Split bins (pay more), garages, spare copies for co-op, tipper bay, auto sorter

#### Tools

Basic hammer + magnet: breaks every material, slowly

Each tool 3 cheap levels; power tools do it faster; careful tools pay a salvage bonus

#### Vehicles

The free pickup (500 kg) + wheelbarrow

Tipper, semi (3 t, E tips), boom lift, excavator, roller

#### Superpowers

None: the whole game works without them

Gate: level 30 + the rock. Levels up only by using powers well (lifting debris, breaking things), never with money. Spirit, strength and telekinesis trees after it

Money (instant payouts) and XP feed every tree. You choose where it goes.

**0-1 h**Tutorial

**1-5 h**Town by hand + pickup. Buy the tools. Level 1-11

**5-15 h**Yard levels 2-5, tipper, boom lift. Level 11-25

**15-30 h**Level 30: the rock. Powers, semi, yard 6-10. Level 25-50

**30 h +**Open play. Every level costs the same

Width = hours. \[theory\] Earn rates are estimates, not measured: 1.5 t per hour by hand, 6 t with the pickup, 10 t with the tipper, 20 t with the semi and powers. XP = 1 per kg, so level 50 (345,000 XP) comes at about 28 h, which hits the 20-30 h target. **Money doesn't:** all 10 tools cost \$2,450 together, about 5 h of pay, while 28 h earns about \$128,000. Agreed: yard levels \$500 to \$40,000 (about \$60,000 total) and vehicles \$2,000 to \$30,000, so there's something worth saving for until about hour 30.

### Clashes found, each with its fix (all 12 agreed)

**Base: in the street, or at the yard?**12:41 says place the base where you start; 15:13 says the base is the recycling yard. *Fix:* the yard is the base. At the job you only drop a small kit (skip, barrow ramp).

**Starter kit**09:23 says claw + magnet; 12:20 says basic hammer + magnet; 15:43 says everyone has the claw. *Fix:* start with the basic hammer + magnet. Once bought, the claw counts as a basic: every player has one.

**Shed slots block the tools tree**A level 1 yard with 3 tool slots would cap your tools. *Fix:* the level 1 shed holds one of every tool; upgrades only add spare copies (co-op) and vehicles.

**No truck at yard level 1**Town hauling without a vehicle is a 2 min sprint per load, which breaks "never tedious". *Fix:* the pickup is free and parked in garage 1.

**Where you get paid**"At the skip", "at the yard bins" and "when the truck is full". *Fix:* you're paid when material goes into a bin or skip (the tutorial site has a skip). The truck shows its load's value while you load it.

**Powers: a mission gate**"Progression never tied to missions", but the rock is in the emergency job. *Fix:* the emergency job appears at level 30 and is the one story gate. Everything else never needs a mission.

**Small tools useless later?**11:11 says higher tiers make small tools unnecessary; 12:41 says every tool has a purpose. *Fix:* big tools are faster, while careful tools (claw, crowbar) pay a salvage bonus for whole pieces.

**Claw only, but brick?**A claw-only player would get stuck at brick and concrete. *Fix:* every material breaks with any tool, just slower (the basic hammer chips brick).

**Spirit's 10 tools vs 4 copies**Spirit uses many copies of a tool, but you own at most 4. *Fix:* Spirit's copies are spectral: they don't need owning.

**Vehicles: called, or spawned?**12:41 says a computer calls vehicles; 15:13 says the garage spawns them at the yard. *Fix:* the garage computer at the yard; you drive the vehicle to the job. The wheelbarrow rides in the truck.

**Big tools: on the back, or vanishing?***Fix:* on the back (2 slots), since it fits "tools are physical".

**New (17:07): one branch per character vs "equip any mix"**Section 4 said mix trees freely. *Fix:* one branch per character, picked at level 30; mixing comes from co-op friends.

**New (17:07): what does a second character keep?**If the yard, money and tools carry over, a second character skips the 20-30 h of progress. *Agreed (Kees 17:10):* each character has its own level, money, yard and tools: a fresh playthrough. Only the tutorial skip (and cosmetics) carry over.

**New (17:07): branch tools vs the shop***Fix:* the blade, the fists and the spirit belong to the powers tree. They're never sold, and they level by use like the powers.

**New (17:07): skipping the tutorial***Fix:* the skip starts in town 1 exactly as the tutorial ends: basic hammer, magnet, the free pickup, the foreman gone.

**Money runs dry at hour 5**Tools total \$2,450, and nothing else has a price yet. *Fix:* price the yard and vehicles as above. XP already paces to about 28 h.

**Scope**Co-op networking, 6+ drivable vehicles with arms, an auto sorter, procedural cities and 3 power trees, all on phones. *Fix:* build in order: solo tutorial + town with pickup + yard 1-3 + basic and power tools, then vehicles, then powers, then co-op.

## 9Lay out your own yard Proposal · Kees 17:11

**My take: yes, but as placing ready-made pieces on a grid, not free building.** The yard computer opens a top-down build mode with the same green/red ghost the carry "place" already uses. You place, move and turn what you own. No walls or roofs to build by hand, so it stays small enough to make well, and it works on phones.

![game-design-8.svg](images/game-design-8.svg)

### Why it has a purpose: the layout makes money

Every machine does one job you can feel in your pay, and a good layout saves walking and driving. Getting faster means cashing in more, and that's the point.

**Bins per material**Sorted material pays its full price; mixed material in one bin pays half. Bins near the drop-off mean short trips.

**Ramp**Barrow or truck straight up to the bin rim, so you tip instead of lifting.

**Crusher**Rubble and concrete pay double. The pay still comes in at once: no waiting for the machine.

**Baler**Steel is pressed into bales, so a truck carries more value per trip.

**Shredder / auto sorter**Tip a mixed load and it sorts itself (the late yard levels).

**Garage pads, shed**More pads = more vehicles ready at once; the shed holds the spare tool copies.

**Clean paths.** Build mode belongs to the yard tree only. The level 1 yard comes laid out and works without touching it: layout is a bonus, never a gate. Expansion plots (\$5k, \$20k, ...) and machines are the big money sink of hours 5-30. Editor-first: a yard layout is level data, so the same pieces can be placed and checked in the editor.

**Ideas taken from:** the snap grid and green/red ghost of Planet Coaster, The Sims and Valheim; machines that each turn one thing into more money, like Satisfactory or Factorio (a lot smaller); the yard theme of junkyard games. Not copied: free-form building and long conveyor chains (too much scope, and they turn the game into a factory game).

### Smallest first version

1.  Build mode from the yard computer: top-down camera, 1 m grid, place/move/turn/store, green/red ghost.
2.  6 pieces: material bins, ramp, garage pad, tool shed, crusher, baler.
3.  The drive lane check: the gate must reach every bin and garage pad (reuses the engine's reachability check, item 156).
4.  The layout is saved per character, and the level 1 default layout is set in the editor.
5.  One expansion plot to buy.

Later: more plots, shredder and auto sorter, decorations. Never: hand-built walls or roofs.

## 10Joints: one library to break and to build Agreed · Kees 19:22

Every building is pieces tied together by joints. The way a joint is tied is the way it's untied, and each kind has its own motion and its own best tool, so every tool has a situation where it shines.

|                       |         |              |                  |                           |
|-----------------------|---------|--------------|------------------|---------------------------|
| Joint                 | Kind    | Undo motion  | Best tool        | Tie motion (construction) |
| Nail                  | point   | pull         | claw hammer      | hammer in                 |
| Screw                 | point   | twist        | impact driver    | twist in                  |
| Bracket               | point   | pry          | crowbar          | screw on                  |
| Rebar (in concrete)   | point   | cut          | grinder          | pour around               |
| Plaster, glue, mortar | surface | pry or smash | crowbar, hammers | spread                    |

**How it works.** A joint adds strength to the bond between two pieces. It lets go when it's overloaded (a hit, the meteorite, too much weight), or when its undo motion is done with the right tool. Joint types are data, edited in the editor: name, model, strength, motion, tool. Houses and sheds place joints the way builders do (nails every 60 cm on the studs, plaster between board and stud), so they hold themselves up with no extra "sturdiness".

**Later DLC: construction.** The same library run the other way: tie pieces together with the tie motion and build houses. The base game is about destruction; the construction game comes after.

Draft from Kees's notes, 6 Dec 2026. Proposals marked; nothing is final.
