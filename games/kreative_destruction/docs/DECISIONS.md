# Kreative Destruction: decisions

Every choice made for this game, newest last, with why. **Open** questions for Kees are at the top;
until he answers, the recommended option is what gets built (or nothing, where it says so).
Changing a decision: write the new one at the bottom and mark the old one "replaced by D-nn".

## Open (waiting for Kees)

| # | Question | Recommended | Other options |
|---|---|---|---|
| Q1 | The stamina buff: Kees said alcohol (VN46). Synty has bottles (SM_Item_Alcohol_01-03). Keep alcohol, or an energy drink, since your kids will play it? | Energy drink (same effect, a bottle model re-labelled), alcohol stays out | Keep alcohol; or both, alcohol only in an adult profile |
| Q2 | The base: is "the little square thing" in the construction pack the portable office (SM_Bld_Portable_Office_01)? In the MVP it stands on the site; towing it to the next house with the ute and a trailer comes in P3. | Yes, the portable office, the ute (SK_Veh_Pickup_01) parked next to it | A shipping container (SM_Prop_Shipping_Container_Small_01) as the base |
| Q3 | The player's look in the MVP: the engine's mannequin (works today, all the climbing and hand placement) or a Synty builder (SK_Chr_Builder_HighVis_01 etc.; needs a check that our body rig drives Synty characters well)? | Mannequin with a Synty hard hat for the MVP; Synty builders as profile looks in P6 | Synty builder from day one |
| Q4 | The houses in the MVP are breakable boxes with wood/brick textures from the material library, not the Synty house wall models: the engine can't yet break a model (bug 218-20, engine request E2). OK to start with boxes and swap to the Synty walls when E2 lands? | Yes: boxes now, Synty walls after E2 (the hut keeps working, only its look changes) | Wait for E2 before the hut |
| Q5 | Health: none (Kees VN46: "there's no health because there's no point"). Stamina is the only bar. Confirm. | No health | - |
| Q6 | Camera in the MVP: third person only (first person with V in P2)? | Third person first | Both from the start |
| Q7 | The tip: in the MVP the skip on site pays at once. The trip to the tip with a truck (VN44: "a fun driving experience") comes in P3. OK? | Skip pays at once in the MVP | The tip from the start |
| Q8 | Vaults with cash (VN45): the construction pack has no safe. Use a safe from another Synty pack you own (which?), or a reinforced concrete box with a cash bag? | A concrete box with a steel door from the material library, until you name a pack | Another pack's safe |
| Q9 | Name and slogan: "Kreative Destruction", tagline "Don't forget your helmet" on the title screen. | As written | - |

## Made

| # | Decision | Why |
|---|---|---|
| D-01 | The game is a project folder, `games/kreative_destruction`, made with `tools/new_game` from the starter template, and built from the root CMakeLists.txt next to the other games (not `games/my_games.cmake`, which is for players' own games). | The project layout Kees asked for (game.json, src, scripts, ui, assets, animation, docs, IDEA.md, TASKS.md); the template brings the walking, climbing and held-item body. |
| D-02 | A new game, not a copy of the destruction demo's C++ (4,400 lines). The game reuses the engine's destruction (`breakable.*`, the material library, the stress solver) and only adds what a game needs: carrying pieces and the skip. | The demo is a showroom of every tool; the game should be small and readable for Kees and a local model. Tools the demo has (guns, C4, jackhammer) come in later phases by porting just that tool. |
| D-03 | Lua first: the site, the hut, tools, money, XP, the foreman, the shop are Lua in `scripts/`; numbers in `scripts/00_balance.lua`. | AGENTS.md rule 2; it reloads while the game runs; a local model can change it safely. |
| D-04 | One small C++ module, `src/CarryModule.cpp`, gives Lua a `carry.*` table (aim at a loose piece, pick it up, drop, throw, find pieces in the skip, take one out). | Lua can't reach the loose pieces of a breakable today (`breakable.*` only knows the whole object). The module uses only `kke/` headers. Asked of the engine as E1 so other games get it too; when it lands the module goes. |
| D-05 | Every Synty POLYGON_Construction model (683) is registered: `docs/ASSETS.md` (a table: model, its part in the game, when) and `scripts/00_assets.lua` (`shared.assets`, the same list for scripts), both made by `tools/make_asset_list.py` from the pack's file list. A model with no part yet is still listed and loadable by name. | Kees: "make every asset that Synty has at least usable in the game, even though we're not using them right away". The engine's kit file (`assets/kits/POLYGON_Construction.kit.json`, docs/KITS.md) will be added as well so generators can ask for "a wall" by role. |
| D-06 | Held tools are the `SM_Tool_*` models (claw hammer, sledgehammer...), not the `SM_Item_*` copies. `SM_Item_Hammer_*` are the ones lying around to pick up. | The pack has both; the Tool ones are the hand-held versions with the handle down. To check on the PC with the asset viewer (grip points, task 218-16). |
| D-07 | The foreman is SK_Chr_Inspector_Male_01 with SM_Item_Clipboard_01. | He looks like the boss (shirt and clipboard), the builders stay free for the player's looks later. |
| D-08 | Money per piece = mass x material price x size bonus (bigger pieces pay up to x3); dust (under 5 cm) pays nothing. Prices in `00_balance.lua`. | VN44: "the bigger the piece you can deliver the more payout"; recycling as the hidden mechanic. |
| D-09 | Swings use clips through `player.strike` (UAL melee clips), with the hit at the clip's contact frame; a two-handed overhead swing for the sledgehammer. Procedural swing and jackhammer recoil later. | Kees wasn't sure (VN45: "procedural or regular animation"); clips work today and look right; recoil needs the procedural body and comes with the jackhammer (P4). |
| D-10 | A hammer blow is a small `breakable.blast` at the hit point: radius and impulse from the tool's power x the strength stat. | It exists in Lua today, breaks bonds round the point and pushes the loose pieces away from the swing; one number turns a tap into a super smash (the end-game shock wave is the same call, bigger). |
| D-11 | The MVP is one job, the foreman's first day on a wooden hut, about 15 minutes, solo. | VN45: "first day on the job ... destroy this wall ... pick up the pieces ... bring them to the container"; the smallest version that has the whole loop. |
| D-12 | Mood `clear_day`, the shared demo controls (docs/INPUT.md), the GameShell title/pause/settings menus. | The same as every demo, so a player who knows one knows them all. |
| D-13 | Sounds from Kees's sound library (`assets/sounds/sound_events.yaml`: wood, brick, metal hits; a coin for the payout). | "Use his real sounds" (standing rule). |
| D-14 | Proof (screenshots, videos, fps) only from the PC (soucouyant); the cloud only compiles and runs `check_game`. | Standing rule: cloud renders are grey and slow. |
