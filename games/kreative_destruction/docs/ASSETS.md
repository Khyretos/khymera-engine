# Kreative Destruction: assets

Made by `tools/make_asset_list.py` (edit its role tables, not this file). Every model of the packs below is registered here, so the game can use any of them by name: `models.load("POLYGON_Construction/SM_Prop_Skip_01")`, or `shared.assets.find("skip")` in a script (`scripts/00_assets.lua`). The packs live on Kees's PC under `assets/synty/` and are never in git; the models the game actually uses are copied into this game's `assets/` by `tools/project/gather_assets.py` (`assets/MANIFEST.md`).

Sounds come from Kees's own sound library (`assets/sounds/sound_events.yaml`, on the PC): wood, brick and metal hits, the coin for a payout. Animations: the UAL (Universal Animation Library) clips the template already uses, plus a two-handed swing for the sledgehammer (docs/DECISIONS.md D-09). Climbs, vaults and wall runs: Universal Animation Library 2 by Quaternius (CC0, <https://quaternius.itch.io/universal-animation-library-2>), the game's own `assets/animations/UAL2.fbx` and `UAL2_RM.fbx`, not in git and not in the engine's download.

| Pack | What it is for | Models |
|---|---|---|
| POLYGON_Construction | The site, the tools, the base, the vehicles (the game's main pack) | 683 |
| POLYGON_Office | Furniture, electronics and junk inside offices and houses (D-24) | 792 |
| POLYGON_Town | Home furniture (beds, couches, kitchens), the street round the site (D-24) | 704 |

| When | Models |
|---|---|
| MVP: the first playable version | 103 |
| P2: more tools, buffs, house parts and furniture | 154 |
| P3: recycling, saws, trailer, skip truck | 26 |
| P4: concrete, breakers, first vehicle | 48 |
| P5: big machines, wrecking ball, C4 | 27 |
| P6: profiles, co-op looks | 37 |
| Registered, no part yet (usable by name any time) | 1784 |

## MVP: the first playable version

| Pack | Model | Part in the game | File in the pack |
|---|---|---|---|
| Construction | `SK_Chr_Inspector_Male_01` | The foreman (tutorial), with the clipboard | `FBX/Chr/SK_Chr_Inspector_Male_01.fbx` |
| Construction | `SK_Veh_Pickup_01` | Your van/ute, parked by the base (driving it: later) | `FBX/SK_Veh_Pickup_01.fbx` |
| Construction | `SK_Veh_Pickup_01_Canopy` | The ute's canopy and toolbox | `FBX/SK_Veh_Pickup_01_Canopy.fbx` |
| Construction | `SK_Veh_Pickup_01_ToolBox` | The ute's canopy and toolbox | `FBX/SK_Veh_Pickup_01_ToolBox.fbx` |
| Construction | `SM_Bld_Portable_Office_01` | The base: the portable office with the computer (shop) | `FBX/SM_Bld_Portable_Office_01.fbx` |
| Construction | `SM_Bld_Portable_Office_Door_01` | The base's door | `FBX/SM_Bld_Portable_Office_Door_01.fbx` |
| Construction | `SM_Bld_Portable_Office_Glass_01` | The base's windows | `FBX/SM_Bld_Portable_Office_Glass_01.fbx` |
| Construction | `SM_Item_Clipboard_01` | The foreman's clipboard (in his hand) | `FBX/SM_Item_Clipboard_01.fbx` |
| Construction | `SM_Prop_Barrier_01` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_01.fbx` |
| Construction | `SM_Prop_Barrier_Long_01` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_Long_01.fbx` |
| Construction | `SM_Prop_Barrier_Long_02_Tarp` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_Long_02_Tarp.fbx` |
| Construction | `SM_Prop_Barrier_Plastic_01` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_Plastic_01.fbx` |
| Construction | `SM_Prop_Barrier_Plastic_02` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_Plastic_02.fbx` |
| Construction | `SM_Prop_Chair_Folding_01` | Chair in the base | `FBX/SM_Prop_Chair_Folding_01.fbx` |
| Construction | `SM_Prop_Cone_01` | Traffic cones at the kerb | `FBX/SM_Prop_Cone_01.fbx` |
| Construction | `SM_Prop_Cone_02` | Traffic cones at the kerb | `FBX/SM_Prop_Cone_02.fbx` |
| Construction | `SM_Prop_Cone_Barrier_01` | Traffic cones at the kerb | `FBX/SM_Prop_Cone_Barrier_01.fbx` |
| Construction | `SM_Prop_Fence_Wire_01` | Site fence round the plot | `FBX/SM_Prop_Fence_Wire_01.fbx` |
| Construction | `SM_Prop_Floodlights_01` | Floodlights by the base | `FBX/SM_Prop_Floodlights_01.fbx` |
| Construction | `SM_Prop_Pallet_01` | Pallets lying on the site | `FBX/SM_Prop_Pallet_01.fbx` |
| Construction | `SM_Prop_Pallet_02` | Pallets lying on the site | `FBX/SM_Prop_Pallet_02.fbx` |
| Construction | `SM_Prop_Pallet_03` | Pallets lying on the site | `FBX/SM_Prop_Pallet_03.fbx` |
| Construction | `SM_Prop_Plank_Stack_01` | Stack of planks by the base | `FBX/SM_Prop_Plank_Stack_01.fbx` |
| Construction | `SM_Prop_Plank_Stack_02` | Stack of planks by the base | `FBX/SM_Prop_Plank_Stack_02.fbx` |
| Construction | `SM_Prop_Plans_01` | House plans on the base's table: the job sheet (what the house is made of) | `FBX/SM_Prop_Plans_01.fbx` |
| Construction | `SM_Prop_Portaloo_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_01.fbx` |
| Construction | `SM_Prop_Portaloo_01_Door` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_01_Door.fbx` |
| Construction | `SM_Prop_Portaloo_Temp_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_Temp_01.fbx` |
| Construction | `SM_Prop_Portaloo_Temp_Bucket_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_Temp_Bucket_01.fbx` |
| Construction | `SM_Prop_Portaloo_Temp_Bucket_Lid_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_Temp_Bucket_Lid_01.fbx` |
| Construction | `SM_Prop_Portaloo_Temp_Door_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_Temp_Door_01.fbx` |
| Construction | `SM_Prop_Sign_01` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_01.fbx` |
| Construction | `SM_Prop_Sign_02` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_02.fbx` |
| Construction | `SM_Prop_Sign_03` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_03.fbx` |
| Construction | `SM_Prop_Sign_04` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_04.fbx` |
| Construction | `SM_Prop_Sign_05` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_05.fbx` |
| Construction | `SM_Prop_Sign_06` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_06.fbx` |
| Construction | `SM_Prop_Sign_07` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_07.fbx` |
| Construction | `SM_Prop_Sign_08` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_08.fbx` |
| Construction | `SM_Prop_Sign_09` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_09.fbx` |
| Construction | `SM_Prop_Sign_10` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_10.fbx` |
| Construction | `SM_Prop_Sign_11` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_11.fbx` |
| Construction | `SM_Prop_Sign_Road_01` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_Road_01.fbx` |
| Construction | `SM_Prop_Sign_Road_02` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_Road_02.fbx` |
| Construction | `SM_Prop_Skip_Large_01` | The skip (the container): drop pieces in to get paid (the PC: SM_Prop_Skip_01 is a small wheelie bin) | `FBX/SM_Prop_Skip_Large_01.fbx` |
| Construction | `SM_Prop_Table_01` | Table in the base under the computer | `FBX/SM_Prop_Table_01.fbx` |
| Construction | `SM_Prop_Wheelbarrow_01` | Wheelbarrow: standing there in the MVP, a cart you push in P2 | `FBX/SM_Prop_Wheelbarrow_01.fbx` |
| Construction | `SM_Prop_Wheelbarrow_Wheel_01` | Wheelbarrow: standing there in the MVP, a cart you push in P2 | `FBX/SM_Prop_Wheelbarrow_Wheel_01.fbx` |
| Construction | `SM_Tool_Hammer_Claw` | Tool: claw hammer, the one you start with (power 1) | `FBX/SM_Tool_Hammer_Claw.fbx` |
| Construction | `SM_Tool_Hammer_Sledge` | Tool: sledgehammer, the first thing you buy ($150, power 4) | `FBX/SM_Tool_Hammer_Sledge.fbx` |
| Construction | `SM_Veh_Pickup_Light_01` | The ute's light bar | `FBX/SM_Veh_Pickup_Light_01.fbx` |
| Office | `SM_Prop_CardboardBox_01` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_01.fbx` |
| Office | `SM_Prop_CardboardBox_02` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_02.fbx` |
| Office | `SM_Prop_CardboardBox_03` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_03.fbx` |
| Office | `SM_Prop_CardboardBox_04` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_04.fbx` |
| Office | `SM_Prop_CardboardBox_05` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_05.fbx` |
| Office | `SM_Prop_Chair_01` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_01.fbx` |
| Office | `SM_Prop_Chair_02` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_02.fbx` |
| Office | `SM_Prop_Chair_03` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_03.fbx` |
| Office | `SM_Prop_Chair_04` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_04.fbx` |
| Office | `SM_Prop_Chair_05` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_05.fbx` |
| Office | `SM_Prop_Chair_06` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_06.fbx` |
| Office | `SM_Prop_Chair_07` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_07.fbx` |
| Office | `SM_Prop_Chair_08` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_08.fbx` |
| Office | `SM_Prop_Chair_09` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_09.fbx` |
| Office | `SM_Prop_CoffeeMachine_01` | Junk: the old coffee machine (Kees 14:10) | `FBX/SM_Prop_CoffeeMachine_01.fbx` |
| Office | `SM_Prop_Rubbish_01` | Junk: rubbish lying about | `FBX/SM_Prop_Rubbish_01.fbx` |
| Office | `SM_Prop_Rubbish_02` | Junk: rubbish lying about | `FBX/SM_Prop_Rubbish_02.fbx` |
| Office | `SM_Prop_Shelf_01` | Furniture: shelf | `FBX/SM_Prop_Shelf_01.fbx` |
| Office | `SM_Prop_Shelf_02` | Furniture: shelf | `FBX/SM_Prop_Shelf_02.fbx` |
| Office | `SM_Prop_Shelf_03` | Furniture: shelf | `FBX/SM_Prop_Shelf_03.fbx` |
| Office | `SM_Prop_Shelf_04` | Furniture: shelf | `FBX/SM_Prop_Shelf_04.fbx` |
| Office | `SM_Prop_Shelf_05` | Furniture: shelf | `FBX/SM_Prop_Shelf_05.fbx` |
| Office | `SM_Prop_Shelf_06` | Furniture: shelf | `FBX/SM_Prop_Shelf_06.fbx` |
| Office | `SM_Prop_Shelf_07` | Furniture: shelf | `FBX/SM_Prop_Shelf_07.fbx` |
| Office | `SM_Prop_Table_01` | Furniture: table | `FBX/SM_Prop_Table_01.fbx` |
| Office | `SM_Prop_Table_02` | Furniture: table | `FBX/SM_Prop_Table_02.fbx` |
| Office | `SM_Prop_Table_03` | Furniture: table | `FBX/SM_Prop_Table_03.fbx` |
| Town | `SM_Prop_Bed_Single_01` | Furniture: single bed (Kees 14:10) | `FBX/SM_Prop_Bed_Single_01.fbx` |
| Town | `SM_Prop_Bed_Single_02` | Furniture: single bed (Kees 14:10) | `FBX/SM_Prop_Bed_Single_02.fbx` |
| Town | `SM_Prop_Bed_Single_03` | Furniture: single bed (Kees 14:10) | `FBX/SM_Prop_Bed_Single_03.fbx` |
| Town | `SM_Prop_Bookshelf_01` | Furniture: bookshelf (wood, paper) | `FBX/SM_Prop_Bookshelf_01.fbx` |
| Town | `SM_Prop_Bookshelf_02` | Furniture: bookshelf (wood, paper) | `FBX/SM_Prop_Bookshelf_02.fbx` |
| Town | `SM_Prop_CardboardBox_01` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_01.fbx` |
| Town | `SM_Prop_CardboardBox_02` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_02.fbx` |
| Town | `SM_Prop_CardboardBox_03` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_03.fbx` |
| Town | `SM_Prop_CardboardBox_04` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_04.fbx` |
| Town | `SM_Prop_CardboardBox_05` | Junk: cardboard box (paper stream later) | `FBX/SM_Prop_CardboardBox_05.fbx` |
| Town | `SM_Prop_Chair_01` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_01.fbx` |
| Town | `SM_Prop_Chair_02` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_02.fbx` |
| Town | `SM_Prop_Chair_03` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_03.fbx` |
| Town | `SM_Prop_Chair_04` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_04.fbx` |
| Town | `SM_Prop_Chair_05` | Furniture: chair (wood/metal), carry or break | `FBX/SM_Prop_Chair_05.fbx` |
| Town | `SM_Prop_CoffeeMachine_01` | Junk: the old coffee machine (Kees 14:10) | `FBX/SM_Prop_CoffeeMachine_01.fbx` |
| Town | `SM_Prop_DiningChair_01` | Furniture: dining chair | `FBX/SM_Prop_DiningChair_01.fbx` |
| Town | `SM_Prop_DiningChair_02` | Furniture: dining chair | `FBX/SM_Prop_DiningChair_02.fbx` |
| Town | `SM_Prop_DiningChair_03` | Furniture: dining chair | `FBX/SM_Prop_DiningChair_03.fbx` |
| Town | `SM_Prop_DiningTable_01` | Furniture: dining table | `FBX/SM_Prop_DiningTable_01.fbx` |
| Town | `SM_Prop_DiningTable_02` | Furniture: dining table | `FBX/SM_Prop_DiningTable_02.fbx` |
| Town | `SM_Prop_Shelf_01` | Furniture: shelf | `FBX/SM_Prop_Shelf_01.fbx` |
| Town | `SM_Prop_Shelf_01_Combined` | Furniture: shelf | `FBX/SM_Prop_Shelf_01_Combined.fbx` |
| Town | `SM_Prop_TrashBag_01` | Junk: rubbish bag (rest stream later) | `FBX/SM_Prop_TrashBag_01.fbx` |
| Town | `SM_Prop_TrashBag_02` | Junk: rubbish bag (rest stream later) | `FBX/SM_Prop_TrashBag_02.fbx` |

## P2: more tools, buffs, house parts and furniture

| Pack | Model | Part in the game | File in the pack |
|---|---|---|---|
| Construction | `SM_Bld_House_Ceiling_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Ceiling_01.fbx` |
| Construction | `SM_Bld_House_Ceiling_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Ceiling_02.fbx` |
| Construction | `SM_Bld_House_Corner_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Corner_01.fbx` |
| Construction | `SM_Bld_House_Corner_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Corner_02.fbx` |
| Construction | `SM_Bld_House_Roof_Beam_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Roof_Beam_01.fbx` |
| Construction | `SM_Bld_House_Truss_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Truss_01.fbx` |
| Construction | `SM_Bld_House_Truss_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Truss_02.fbx` |
| Construction | `SM_Bld_House_Wall_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_01.fbx` |
| Construction | `SM_Bld_House_Wall_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_02.fbx` |
| Construction | `SM_Bld_House_Wall_03` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_03.fbx` |
| Construction | `SM_Bld_House_Wall_04` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_04.fbx` |
| Construction | `SM_Bld_House_Wall_Door_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Door_01.fbx` |
| Construction | `SM_Bld_House_Wall_Door_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Door_02.fbx` |
| Construction | `SM_Bld_House_Wall_Door_03` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Door_03.fbx` |
| Construction | `SM_Bld_House_Wall_Door_04` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Door_04.fbx` |
| Construction | `SM_Bld_House_Wall_Window_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Window_01.fbx` |
| Construction | `SM_Bld_House_Wall_Window_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Window_02.fbx` |
| Construction | `SM_Bld_House_Wall_Window_03` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Window_03.fbx` |
| Construction | `SM_Bld_House_Wall_Window_04` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Window_04.fbx` |
| Construction | `SM_Chr_Attach_Helmet_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_01.fbx` |
| Construction | `SM_Chr_Attach_Helmet_02` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_02.fbx` |
| Construction | `SM_Chr_Attach_Helmet_Backwards_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Backwards_01.fbx` |
| Construction | `SM_Chr_Attach_Helmet_Earmuffs_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Earmuffs_01.fbx` |
| Construction | `SM_Chr_Attach_Helmet_Earmuffs_02` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Earmuffs_02.fbx` |
| Construction | `SM_Chr_Attach_Helmet_Goggles_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Goggles_01.fbx` |
| Construction | `SM_Chr_Attach_Helmet_Hat_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Hat_01.fbx` |
| Construction | `SM_Item_Alcohol_01` | Buff: the stamina drink Kees named (alcohol); open question Q1 | `FBX/SM_Item_Alcohol_01.fbx` |
| Construction | `SM_Item_Alcohol_02` | Buff: the stamina drink Kees named (alcohol); open question Q1 | `FBX/SM_Item_Alcohol_02.fbx` |
| Construction | `SM_Item_Alcohol_03` | Buff: the stamina drink Kees named (alcohol); open question Q1 | `FBX/SM_Item_Alcohol_03.fbx` |
| Construction | `SM_Item_Flask_Mug_01` | Buff: coffee, more speed for a while (VN46) | `FBX/SM_Item_Flask_Mug_01.fbx` |
| Construction | `SM_Item_Hammer_Claw` | World copies of the hammers: a hammer lying in the van to pick up | `FBX/SM_Item_Hammer_Claw.fbx` |
| Construction | `SM_Item_Hammer_Mallet` | World copies of the hammers: a hammer lying in the van to pick up | `FBX/SM_Item_Hammer_Mallet.fbx` |
| Construction | `SM_Item_Hammer_Sledge` | World copies of the hammers: a hammer lying in the van to pick up | `FBX/SM_Item_Hammer_Sledge.fbx` |
| Construction | `SM_Item_Radio_01` | Radio in the base: the game's music comes from it | `FBX/SM_Item_Radio_01.fbx` |
| Construction | `SM_Prop_Drink_Dispenser_01` | Water cooler in the base (rest: stamina back faster) | `FBX/SM_Prop_Drink_Dispenser_01.fbx` |
| Construction | `SM_Prop_Radio_01` | Site radio (music, the foreman's jokes) | `FBX/SM_Prop_Radio_01.fbx` |
| Construction | `SM_Tool_Crowbar_01` | Tool: crowbar, prise planks and boards off whole (pay more) | `FBX/SM_Tool_Crowbar_01.fbx` |
| Construction | `SM_Tool_Hammer_Mallet` | Tool: mallet ($60, power 2, fast swings) | `FBX/SM_Tool_Hammer_Mallet.fbx` |
| Construction | `SM_Tool_Prybar_01` | Tool: pry bar, as the crowbar, smaller | `FBX/SM_Tool_Prybar_01.fbx` |
| Office | `SM_Prop_Cabinets_01` | Furniture: cabinet | `FBX/SM_Prop_Cabinets_01.fbx` |
| Office | `SM_Prop_Cabinets_02` | Furniture: cabinet | `FBX/SM_Prop_Cabinets_02.fbx` |
| Office | `SM_Prop_Cabinets_03` | Furniture: cabinet | `FBX/SM_Prop_Cabinets_03.fbx` |
| Office | `SM_Prop_Computer_Keyboard_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Keyboard_01.fbx` |
| Office | `SM_Prop_Computer_Keyboard_02` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Keyboard_02.fbx` |
| Office | `SM_Prop_Computer_Monitor_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Monitor_01.fbx` |
| Office | `SM_Prop_Computer_Monitor_02` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Monitor_02.fbx` |
| Office | `SM_Prop_Computer_Monitor_03` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Monitor_03.fbx` |
| Office | `SM_Prop_Computer_Monitor_04` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Monitor_04.fbx` |
| Office | `SM_Prop_Computer_Monitor_05` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Monitor_05.fbx` |
| Office | `SM_Prop_Computer_Monitor_Curved_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Monitor_Curved_01.fbx` |
| Office | `SM_Prop_Computer_Monitor_Double_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Monitor_Double_01.fbx` |
| Office | `SM_Prop_Computer_Monitor_Triple_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Monitor_Triple_01.fbx` |
| Office | `SM_Prop_Computer_Mouse_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Mouse_01.fbx` |
| Office | `SM_Prop_Computer_Mouse_02` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Mouse_02.fbx` |
| Office | `SM_Prop_Computer_Mouse_03` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Mouse_03.fbx` |
| Office | `SM_Prop_Computer_Mousepad_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Mousepad_01.fbx` |
| Office | `SM_Prop_Computer_Mousepad_02` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Mousepad_02.fbx` |
| Office | `SM_Prop_Computer_Mousepad_03` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Mousepad_03.fbx` |
| Office | `SM_Prop_Computer_Setup_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Setup_01.fbx` |
| Office | `SM_Prop_Computer_Setup_02` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Setup_02.fbx` |
| Office | `SM_Prop_Computer_Tower_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Tower_01.fbx` |
| Office | `SM_Prop_Computer_Tower_02` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Tower_02.fbx` |
| Office | `SM_Prop_Computer_Tower_Flat_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Tower_Flat_01.fbx` |
| Office | `SM_Prop_Computer_Tower_Modern_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Tower_Modern_01.fbx` |
| Office | `SM_Prop_Couch_01` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_01.fbx` |
| Office | `SM_Prop_Couch_02` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_02.fbx` |
| Office | `SM_Prop_Couch_03` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_03.fbx` |
| Office | `SM_Prop_Couch_04` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_04.fbx` |
| Office | `SM_Prop_Couch_05` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_05.fbx` |
| Office | `SM_Prop_Couch_06` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_06.fbx` |
| Office | `SM_Prop_Desk_01` | Furniture: desk | `FBX/SM_Prop_Desk_01.fbx` |
| Office | `SM_Prop_Desk_02` | Furniture: desk | `FBX/SM_Prop_Desk_02.fbx` |
| Office | `SM_Prop_Desk_03` | Furniture: desk | `FBX/SM_Prop_Desk_03.fbx` |
| Office | `SM_Prop_Desk_04` | Furniture: desk | `FBX/SM_Prop_Desk_04.fbx` |
| Office | `SM_Prop_Desk_05` | Furniture: desk | `FBX/SM_Prop_Desk_05.fbx` |
| Office | `SM_Prop_Desk_06` | Furniture: desk | `FBX/SM_Prop_Desk_06.fbx` |
| Office | `SM_Prop_Desk_Standing_01` | Furniture: desk | `FBX/SM_Prop_Desk_Standing_01.fbx` |
| Office | `SM_Prop_Desk_Treadmill_01` | Furniture: desk | `FBX/SM_Prop_Desk_Treadmill_01.fbx` |
| Office | `SM_Prop_Fridge_01` | Appliance: fridge (metal stream later) | `FBX/SM_Prop_Fridge_01.fbx` |
| Office | `SM_Prop_Fridge_02` | Appliance: fridge (metal stream later) | `FBX/SM_Prop_Fridge_02.fbx` |
| Office | `SM_Prop_Kettle_01` | Appliance: kettle | `FBX/SM_Prop_Kettle_01.fbx` |
| Office | `SM_Prop_Kettle_01_Base_01` | Appliance: kettle | `FBX/SM_Prop_Kettle_01_Base_01.fbx` |
| Office | `SM_Prop_Kitchen_Cabinet_01` | Furniture: kitchen cabinet | `FBX/SM_Prop_Kitchen_Cabinet_01.fbx` |
| Office | `SM_Prop_LampPost_01` | Furniture: lamp | `FBX/SM_Prop_LampPost_01.fbx` |
| Office | `SM_Prop_Microwave_01` | Appliance: microwave | `FBX/SM_Prop_Microwave_01.fbx` |
| Office | `SM_Prop_Monitor_Crt_01` | Electronics: old monitor | `FBX/SM_Prop_Monitor_Crt_01.fbx` |
| Office | `SM_Prop_Plant_01` | House plant (green waste later) | `FBX/SM_Prop_Plant_01.fbx` |
| Office | `SM_Prop_Plant_02` | House plant (green waste later) | `FBX/SM_Prop_Plant_02.fbx` |
| Office | `SM_Prop_Plant_03` | House plant (green waste later) | `FBX/SM_Prop_Plant_03.fbx` |
| Office | `SM_Prop_Plant_04` | House plant (green waste later) | `FBX/SM_Prop_Plant_04.fbx` |
| Office | `SM_Prop_Plant_05` | House plant (green waste later) | `FBX/SM_Prop_Plant_05.fbx` |
| Office | `SM_Prop_Plant_06` | House plant (green waste later) | `FBX/SM_Prop_Plant_06.fbx` |
| Office | `SM_Prop_Plant_07` | House plant (green waste later) | `FBX/SM_Prop_Plant_07.fbx` |
| Office | `SM_Prop_Plant_08` | House plant (green waste later) | `FBX/SM_Prop_Plant_08.fbx` |
| Office | `SM_Prop_Plant_09` | House plant (green waste later) | `FBX/SM_Prop_Plant_09.fbx` |
| Office | `SM_Prop_Plant_10` | House plant (green waste later) | `FBX/SM_Prop_Plant_10.fbx` |
| Office | `SM_Prop_Plant_11` | House plant (green waste later) | `FBX/SM_Prop_Plant_11.fbx` |
| Office | `SM_Prop_Plant_12` | House plant (green waste later) | `FBX/SM_Prop_Plant_12.fbx` |
| Office | `SM_Prop_Plant_13` | House plant (green waste later) | `FBX/SM_Prop_Plant_13.fbx` |
| Office | `SM_Prop_Plant_14` | House plant (green waste later) | `FBX/SM_Prop_Plant_14.fbx` |
| Office | `SM_Prop_Plant_Flowers_01` | House plant (green waste later) | `FBX/SM_Prop_Plant_Flowers_01.fbx` |
| Office | `SM_Prop_Plant_Flowers_02` | House plant (green waste later) | `FBX/SM_Prop_Plant_Flowers_02.fbx` |
| Office | `SM_Prop_TV_Wall_01` | Electronics: TV and cabinet | `FBX/SM_Prop_TV_Wall_01.fbx` |
| Town | `SM_Env_DirtPatch_01` | Dirt in the house: shovel it into the container (later) | `FBX/SM_Env_DirtPatch_01.fbx` |
| Town | `SM_Prop_Bed_Bunk_01` | Furniture: beds | `FBX/SM_Prop_Bed_Bunk_01.fbx` |
| Town | `SM_Prop_Bed_Double_01` | Furniture: beds | `FBX/SM_Prop_Bed_Double_01.fbx` |
| Town | `SM_Prop_Bed_Double_02` | Furniture: beds | `FBX/SM_Prop_Bed_Double_02.fbx` |
| Town | `SM_Prop_Bed_Double_03` | Furniture: beds | `FBX/SM_Prop_Bed_Double_03.fbx` |
| Town | `SM_Prop_Cabinet_01` | Furniture: cabinet | `FBX/SM_Prop_Cabinet_01.fbx` |
| Town | `SM_Prop_Computer_Keyboard_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Keyboard_01.fbx` |
| Town | `SM_Prop_Computer_Mouse_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Mouse_01.fbx` |
| Town | `SM_Prop_Computer_Screen_01` | Electronics: computer parts (e-waste stream later) | `FBX/SM_Prop_Computer_Screen_01.fbx` |
| Town | `SM_Prop_Couch_01` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_01.fbx` |
| Town | `SM_Prop_Couch_02` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_02.fbx` |
| Town | `SM_Prop_Couch_03` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_03.fbx` |
| Town | `SM_Prop_Couch_04` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_04.fbx` |
| Town | `SM_Prop_Couch_05` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_05.fbx` |
| Town | `SM_Prop_Couch_06` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_06.fbx` |
| Town | `SM_Prop_Couch_07` | Furniture: couch (heavy: two hands or two players) | `FBX/SM_Prop_Couch_07.fbx` |
| Town | `SM_Prop_Desk_01` | Furniture: desk | `FBX/SM_Prop_Desk_01.fbx` |
| Town | `SM_Prop_Desk_02` | Furniture: desk | `FBX/SM_Prop_Desk_02.fbx` |
| Town | `SM_Prop_Dresser_01` | Furniture: dresser | `FBX/SM_Prop_Dresser_01.fbx` |
| Town | `SM_Prop_Dresser_01_Combined` | Furniture: dresser | `FBX/SM_Prop_Dresser_01_Combined.fbx` |
| Town | `SM_Prop_Dresser_02` | Furniture: dresser | `FBX/SM_Prop_Dresser_02.fbx` |
| Town | `SM_Prop_Dresser_02_Combined` | Furniture: dresser | `FBX/SM_Prop_Dresser_02_Combined.fbx` |
| Town | `SM_Prop_Dresser_03` | Furniture: dresser | `FBX/SM_Prop_Dresser_03.fbx` |
| Town | `SM_Prop_Dresser_03_Combined` | Furniture: dresser | `FBX/SM_Prop_Dresser_03_Combined.fbx` |
| Town | `SM_Prop_FridgeDrinks_01` | Appliance: fridge (metal stream later) | `FBX/SM_Prop_FridgeDrinks_01.fbx` |
| Town | `SM_Prop_KitchenCabinet_01` | Furniture: kitchen cabinet | `FBX/SM_Prop_KitchenCabinet_01.fbx` |
| Town | `SM_Prop_Kitchen_Fridge_01` | Appliance: fridge (metal stream later) | `FBX/SM_Prop_Kitchen_Fridge_01.fbx` |
| Town | `SM_Prop_Kitchen_Fridge_02` | Appliance: fridge (metal stream later) | `FBX/SM_Prop_Kitchen_Fridge_02.fbx` |
| Town | `SM_Prop_LampStanding_01` | Furniture: lamp | `FBX/SM_Prop_LampStanding_01.fbx` |
| Town | `SM_Prop_LampStanding_02` | Furniture: lamp | `FBX/SM_Prop_LampStanding_02.fbx` |
| Town | `SM_Prop_Lamp_01` | Furniture: lamp | `FBX/SM_Prop_Lamp_01.fbx` |
| Town | `SM_Prop_Lamp_02` | Furniture: lamp | `FBX/SM_Prop_Lamp_02.fbx` |
| Town | `SM_Prop_Lamp_03` | Furniture: lamp | `FBX/SM_Prop_Lamp_03.fbx` |
| Town | `SM_Prop_Microwave_01` | Appliance: microwave | `FBX/SM_Prop_Microwave_01.fbx` |
| Town | `SM_Prop_Plant_01` | House plant (green waste later) | `FBX/SM_Prop_Plant_01.fbx` |
| Town | `SM_Prop_Plant_02` | House plant (green waste later) | `FBX/SM_Prop_Plant_02.fbx` |
| Town | `SM_Prop_PotPlant_01` | House plant (green waste later) | `FBX/SM_Prop_PotPlant_01.fbx` |
| Town | `SM_Prop_PotPlant_02` | House plant (green waste later) | `FBX/SM_Prop_PotPlant_02.fbx` |
| Town | `SM_Prop_PotPlant_03` | House plant (green waste later) | `FBX/SM_Prop_PotPlant_03.fbx` |
| Town | `SM_Prop_PotPlant_04` | House plant (green waste later) | `FBX/SM_Prop_PotPlant_04.fbx` |
| Town | `SM_Prop_PotPlant_05` | House plant (green waste later) | `FBX/SM_Prop_PotPlant_05.fbx` |
| Town | `SM_Prop_PotPlant_Hanging_01` | House plant (green waste later) | `FBX/SM_Prop_PotPlant_Hanging_01.fbx` |
| Town | `SM_Prop_PotPlant_Hanging_02` | House plant (green waste later) | `FBX/SM_Prop_PotPlant_Hanging_02.fbx` |
| Town | `SM_Prop_TVCabinet_01` | Electronics: TV and cabinet | `FBX/SM_Prop_TVCabinet_01.fbx` |
| Town | `SM_Prop_TVCabinet_01_Combined` | Electronics: TV and cabinet | `FBX/SM_Prop_TVCabinet_01_Combined.fbx` |
| Town | `SM_Prop_TVCabinet_02` | Electronics: TV and cabinet | `FBX/SM_Prop_TVCabinet_02.fbx` |
| Town | `SM_Prop_TVCabinet_02_Combined` | Electronics: TV and cabinet | `FBX/SM_Prop_TVCabinet_02_Combined.fbx` |
| Town | `SM_Prop_Wardrobe_01` | Furniture: wardrobe | `FBX/SM_Prop_Wardrobe_01.fbx` |
| Town | `SM_Prop_Wardrobe_01_Combined` | Furniture: wardrobe | `FBX/SM_Prop_Wardrobe_01_Combined.fbx` |
| Town | `SM_Prop_Wardrobe_02` | Furniture: wardrobe | `FBX/SM_Prop_Wardrobe_02.fbx` |
| Town | `SM_Prop_Wardrobe_02_Combined` | Furniture: wardrobe | `FBX/SM_Prop_Wardrobe_02_Combined.fbx` |

## P3: recycling, saws, trailer, skip truck

| Pack | Model | Part in the game | File in the pack |
|---|---|---|---|
| Construction | `SK_Veh_Trailer_01` | Trailer: tow the base to the next house (VN46 relocate the base) | `FBX/SK_Veh_Trailer_01.fbx` |
| Construction | `SK_Veh_Trailer_02` | Trailer: tow the base to the next house (VN46 relocate the base) | `FBX/SK_Veh_Trailer_02.fbx` |
| Construction | `SK_Veh_Truck_01` | The truck itself (cab and chassis) | `FBX/SK_Veh_Truck_01.fbx` |
| Construction | `SK_Veh_Truck_01_DumpTray_01` | Dump truck trays: loose rubble to the tip | `FBX/SK_Veh_Truck_01_DumpTray_01.fbx` |
| Construction | `SK_Veh_Truck_01_DumpTray_02` | Dump truck trays: loose rubble to the tip | `FBX/SK_Veh_Truck_01_DumpTray_02.fbx` |
| Construction | `SK_Veh_Truck_01_DumpsterTray` | The skip truck: carry a full skip to the tip (VN44) | `FBX/SK_Veh_Truck_01_DumpsterTray.fbx` |
| Construction | `SM_Prop_HandTrolley_01` | Hand trolley: carry two heavy pieces at once | `FBX/SM_Prop_HandTrolley_01.fbx` |
| Construction | `SM_Prop_HandTrolley_Wheel_01` | Hand trolley: carry two heavy pieces at once | `FBX/SM_Prop_HandTrolley_Wheel_01.fbx` |
| Construction | `SM_Prop_HandTrolley_Wheel_02` | Hand trolley: carry two heavy pieces at once | `FBX/SM_Prop_HandTrolley_Wheel_02.fbx` |
| Construction | `SM_Prop_Skip_01` | A small wheelie bin (junk sorting, P3 recycling) | `FBX/SM_Prop_Skip_01.fbx` |
| Construction | `SM_Tool_Angle_Grinder_01` | Tool: angle grinder, cuts steel and rebar (sparks) | `FBX/SM_Tool_Angle_Grinder_01.fbx` |
| Construction | `SM_Tool_Angle_Grinder_01_Battery` | Tool: angle grinder, cuts steel and rebar (sparks) | `FBX/SM_Tool_Angle_Grinder_01_Battery.fbx` |
| Construction | `SM_Tool_Angle_Grinder_01_Disk` | Tool: angle grinder, cuts steel and rebar (sparks) | `FBX/SM_Tool_Angle_Grinder_01_Disk.fbx` |
| Construction | `SM_Tool_Angle_Grinder_01_Trigger` | Tool: angle grinder, cuts steel and rebar (sparks) | `FBX/SM_Tool_Angle_Grinder_01_Trigger.fbx` |
| Construction | `SM_Tool_Circular_Saw_01` | Tool: circular saw, faster cuts (body, battery, blade, trigger) | `FBX/SM_Tool_Circular_Saw_01.fbx` |
| Construction | `SM_Tool_Circular_Saw_01_Battery` | Tool: circular saw, faster cuts (body, battery, blade, trigger) | `FBX/SM_Tool_Circular_Saw_01_Battery.fbx` |
| Construction | `SM_Tool_Circular_Saw_01_Blade` | Tool: circular saw, faster cuts (body, battery, blade, trigger) | `FBX/SM_Tool_Circular_Saw_01_Blade.fbx` |
| Construction | `SM_Tool_Circular_Saw_01_Trigger` | Tool: circular saw, faster cuts (body, battery, blade, trigger) | `FBX/SM_Tool_Circular_Saw_01_Trigger.fbx` |
| Construction | `SM_Tool_Handsaw_01` | Tool: handsaw, cut beams and plywood (needs engine cut E3) | `FBX/SM_Tool_Handsaw_01.fbx` |
| Construction | `SM_Tool_Handsaw_02` | Tool: handsaw, cut beams and plywood (needs engine cut E3) | `FBX/SM_Tool_Handsaw_02.fbx` |
| Construction | `SM_Tool_Saber_Saw_01` | Tool: saber saw, cuts beams in place | `FBX/SM_Tool_Saber_Saw_01.fbx` |
| Construction | `SM_Tool_Saber_Saw_01_Battery` | Tool: saber saw, cuts beams in place | `FBX/SM_Tool_Saber_Saw_01_Battery.fbx` |
| Construction | `SM_Tool_Saber_Saw_01_Blade` | Tool: saber saw, cuts beams in place | `FBX/SM_Tool_Saber_Saw_01_Blade.fbx` |
| Construction | `SM_Tool_Saber_Saw_01_Trigger` | Tool: saber saw, cuts beams in place | `FBX/SM_Tool_Saber_Saw_01_Trigger.fbx` |
| Construction | `SM_Veh_Truck_01_DumpTray_01_Dirt_01` | Dirt load in the dump tray | `FBX/SM_Veh_Truck_01_DumpTray_01_Dirt_01.fbx` |
| Construction | `SM_Veh_Truck_01_DumpTray_02_Dirt_01` | Dirt load in the dump tray | `FBX/SM_Veh_Truck_01_DumpTray_02_Dirt_01.fbx` |

## P4: concrete, breakers, first vehicle

| Pack | Model | Part in the game | File in the pack |
|---|---|---|---|
| Construction | `SK_Veh_Mini_Loader_01` | Mini loader (bobcat): the first vehicle you can buy | `FBX/SK_Veh_Mini_Loader_01.fbx` |
| Construction | `SK_Veh_Mini_Loader_02` | Mini loader (bobcat): the first vehicle you can buy | `FBX/SK_Veh_Mini_Loader_02.fbx` |
| Construction | `SM_Bld_ConcreteFrame_Pillar_01` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_01.fbx` |
| Construction | `SM_Bld_ConcreteFrame_Pillar_02` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_02.fbx` |
| Construction | `SM_Bld_ConcreteFrame_Pillar_03` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_03.fbx` |
| Construction | `SM_Bld_ConcreteFrame_Pillar_Short_01` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_Short_01.fbx` |
| Construction | `SM_Bld_ConcreteFrame_Pillar_Short_02` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_Short_02.fbx` |
| Construction | `SM_Bld_ConcreteFrame_Pillar_Short_03` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_Short_03.fbx` |
| Construction | `SM_Bld_ConcreteFrame_Wall_01` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Wall_01.fbx` |
| Construction | `SM_Bld_ConcreteFrame_Wall_02` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Wall_02.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Pillar_01` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_01.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Pillar_02` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_02.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Pillar_03` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_03.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Pillar_Short_01` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_Short_01.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Pillar_Short_02` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_Short_02.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Pillar_Short_03` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_Short_03.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Wall_01` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_01.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Wall_02` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_02.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Wall_03` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_03.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Wall_04` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_04.fbx` |
| Construction | `SM_Bld_ConcreteRebar_Wall_05` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_05.fbx` |
| Construction | `SM_Bld_Concrete_Floor_01` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Floor_01.fbx` |
| Construction | `SM_Bld_Concrete_Floor_02` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Floor_02.fbx` |
| Construction | `SM_Bld_Concrete_Floor_03` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Floor_03.fbx` |
| Construction | `SM_Bld_Concrete_Floor_04` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Floor_04.fbx` |
| Construction | `SM_Bld_Concrete_Pillar_01` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_01.fbx` |
| Construction | `SM_Bld_Concrete_Pillar_02` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_02.fbx` |
| Construction | `SM_Bld_Concrete_Pillar_03` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_03.fbx` |
| Construction | `SM_Bld_Concrete_Pillar_Short_01` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_Short_01.fbx` |
| Construction | `SM_Bld_Concrete_Pillar_Short_02` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_Short_02.fbx` |
| Construction | `SM_Bld_Concrete_Pillar_Short_03` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_Short_03.fbx` |
| Construction | `SM_Bld_Concrete_Slab_04` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Slab_04.fbx` |
| Construction | `SM_Bld_Concrete_Wall_01` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Wall_01.fbx` |
| Construction | `SM_Bld_Concrete_Wall_02` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Wall_02.fbx` |
| Construction | `SM_Prop_Rubble_Concrete_01` | Rubble piles (scenery; small pieces of concrete look) | `FBX/SM_Prop_Rubble_Concrete_01.fbx` |
| Construction | `SM_Prop_Rubble_Concrete_02` | Rubble piles (scenery; small pieces of concrete look) | `FBX/SM_Prop_Rubble_Concrete_02.fbx` |
| Construction | `SM_Prop_Rubble_Concrete_03` | Rubble piles (scenery; small pieces of concrete look) | `FBX/SM_Prop_Rubble_Concrete_03.fbx` |
| Construction | `SM_Tool_Concrete_Breaker_Hand_01` | Tool: hand breaker, floors and walls, some recoil | `FBX/SM_Tool_Concrete_Breaker_Hand_01.fbx` |
| Construction | `SM_Tool_Concrete_Breaker_Hand_01_Battery` | Tool: hand breaker, floors and walls, some recoil | `FBX/SM_Tool_Concrete_Breaker_Hand_01_Battery.fbx` |
| Construction | `SM_Tool_Concrete_Breaker_Hand_01_Bit` | Tool: hand breaker, floors and walls, some recoil | `FBX/SM_Tool_Concrete_Breaker_Hand_01_Bit.fbx` |
| Construction | `SM_Tool_Concrete_Breaker_Hand_01_Trigger` | Tool: hand breaker, floors and walls, some recoil | `FBX/SM_Tool_Concrete_Breaker_Hand_01_Trigger.fbx` |
| Construction | `SM_Tool_Concrete_Breaker_Jackhammer_01` | Tool: jackhammer, foundations and vaults, strong recoil to hold steady | `FBX/SM_Tool_Concrete_Breaker_Jackhammer_01.fbx` |
| Construction | `SM_Tool_Concrete_Breaker_Jackhammer_01_Bit` | Tool: jackhammer, foundations and vaults, strong recoil to hold steady | `FBX/SM_Tool_Concrete_Breaker_Jackhammer_01_Bit.fbx` |
| Construction | `SM_Tool_Concrete_Saw_01` | Tool: concrete saw, cuts slabs into pieces you can carry | `FBX/SM_Tool_Concrete_Saw_01.fbx` |
| Construction | `SM_Tool_Concrete_Saw_01_Blade` | Tool: concrete saw, cuts slabs into pieces you can carry | `FBX/SM_Tool_Concrete_Saw_01_Blade.fbx` |
| Construction | `SM_Tool_Torch_01` | Tool: torch (flashlight) for dark rooms and vaults | `FBX/SM_Tool_Torch_01.fbx` |
| Construction | `SM_Tool_Torch_01_Battery` | Tool: torch (flashlight) for dark rooms and vaults | `FBX/SM_Tool_Torch_01_Battery.fbx` |
| Construction | `SM_Tool_Torch_01_Triger` | Tool: torch (flashlight) for dark rooms and vaults | `FBX/SM_Tool_Torch_01_Triger.fbx` |

## P5: big machines, wrecking ball, C4

| Pack | Model | Part in the game | File in the pack |
|---|---|---|---|
| Construction | `SK_Veh_Crane_01` | Crane and wrecking balls: drive the wrecking ball (VN44) | `FBX/SK_Veh_Crane_01.fbx` |
| Construction | `SK_Veh_Crane_01_WreckingBall_01` | Crane and wrecking balls: drive the wrecking ball (VN44) | `FBX/SK_Veh_Crane_01_WreckingBall_01.fbx` |
| Construction | `SK_Veh_Crane_01_WreckingBall_02` | Crane and wrecking balls: drive the wrecking ball (VN44) | `FBX/SK_Veh_Crane_01_WreckingBall_02.fbx` |
| Construction | `SK_Veh_Excavator_01` | Excavators: dig foundations, knock walls | `FBX/SK_Veh_Excavator_01.fbx` |
| Construction | `SK_Veh_Excavator_02` | Excavators: dig foundations, knock walls | `FBX/SK_Veh_Excavator_02.fbx` |
| Construction | `SK_Veh_Excavator_02_Auger_01` | Excavators: dig foundations, knock walls | `FBX/SK_Veh_Excavator_02_Auger_01.fbx` |
| Construction | `SK_Veh_Excavator_02_Breaker_01` | Excavator breaker arm | `FBX/SK_Veh_Excavator_02_Breaker_01.fbx` |
| Construction | `SK_Veh_Loader_01` | Loader: scoop rubble into the truck | `FBX/SK_Veh_Loader_01.fbx` |
| Construction | `SM_Bld_Crane_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_01.fbx` |
| Construction | `SM_Bld_Crane_Hook_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Hook_01.fbx` |
| Construction | `SM_Bld_Crane_Hook_Beams_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Hook_Beams_01.fbx` |
| Construction | `SM_Bld_Crane_Hook_Container_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Hook_Container_01.fbx` |
| Construction | `SM_Bld_Crane_Hook_Wire_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Hook_Wire_01.fbx` |
| Construction | `SM_Bld_Crane_Section_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Section_01.fbx` |
| Construction | `SM_Bld_Crane_Slide_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Slide_01.fbx` |
| Construction | `SM_Bld_Crane_Top_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Top_01.fbx` |
| Construction | `SM_Item_WalkieTalkie_01` | C4 detonator later (the destruction demo uses it the same way) | `FBX/SM_Item_WalkieTalkie_01.fbx` |
| Construction | `SM_Tool_Drill_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_01.fbx` |
| Construction | `SM_Tool_Drill_Battery_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_Battery_01.fbx` |
| Construction | `SM_Tool_Drill_Bit_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_Bit_01.fbx` |
| Construction | `SM_Tool_Drill_Chuck_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_Chuck_01.fbx` |
| Construction | `SM_Tool_Drill_Trigger_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_Trigger_01.fbx` |
| Construction | `SM_Veh_Bulldozer_01` | Bulldozer: push rubble | `FBX/SM_Veh_Bulldozer_01.fbx` |
| Construction | `SM_Veh_Excavator_01_Bucket_02` | Excavator buckets | `FBX/SM_Veh_Excavator_01_Bucket_02.fbx` |
| Construction | `SM_Veh_Excavator_02_Bucket_01` | Excavator buckets | `FBX/SM_Veh_Excavator_02_Bucket_01.fbx` |
| Construction | `SM_Veh_Excavator_02_Bucket_02` | Excavator buckets | `FBX/SM_Veh_Excavator_02_Bucket_02.fbx` |
| Construction | `SM_Veh_Loader_01_Bucket` | Loader bucket | `FBX/SM_Veh_Loader_01_Bucket.fbx` |

## P6: profiles, co-op looks

| Pack | Model | Part in the game | File in the pack |
|---|---|---|---|
| Construction | `SK_Chr_Builder_Female_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Female_01.fbx` |
| Construction | `SK_Chr_Builder_Harness_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Harness_01.fbx` |
| Construction | `SK_Chr_Builder_HighVis_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_HighVis_01.fbx` |
| Construction | `SK_Chr_Builder_Male_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Male_01.fbx` |
| Construction | `SK_Chr_Builder_Overalls_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Overalls_01.fbx` |
| Construction | `SK_Chr_Builder_Raincoat_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Raincoat_01.fbx` |
| Construction | `SK_Chr_Builder_Singlet_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Singlet_01.fbx` |
| Construction | `SK_Chr_Inspector_Female_01` | Second foreman / job inspector | `FBX/Chr/SK_Chr_Inspector_Female_01.fbx` |
| Construction | `SM_Chr_Attach_Beard_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_01.fbx` |
| Construction | `SM_Chr_Attach_Beard_02` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_02.fbx` |
| Construction | `SM_Chr_Attach_Beard_03` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_03.fbx` |
| Construction | `SM_Chr_Attach_Beard_Grey_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_Grey_01.fbx` |
| Construction | `SM_Chr_Attach_Beard_Grey_02` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_Grey_02.fbx` |
| Construction | `SM_Chr_Attach_BeltLoop_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_BeltLoop_01.fbx` |
| Construction | `SM_Chr_Attach_BeltLoop_Chisel_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_BeltLoop_Chisel_01.fbx` |
| Construction | `SM_Chr_Attach_BeltLoop_Hammer_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_BeltLoop_Hammer_01.fbx` |
| Construction | `SM_Chr_Attach_BeltLoop_Screwdriver_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_BeltLoop_Screwdriver_01.fbx` |
| Construction | `SM_Chr_Attach_Cigarette_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Cigarette_01.fbx` |
| Construction | `SM_Chr_Attach_Cigarette_02` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Cigarette_02.fbx` |
| Construction | `SM_Chr_Attach_Earmuffs_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Earmuffs_01.fbx` |
| Construction | `SM_Chr_Attach_FaceShield_Mesh_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FaceShield_Mesh_01.fbx` |
| Construction | `SM_Chr_Attach_FaceShield_Mesh_Screen_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FaceShield_Mesh_Screen_01.fbx` |
| Construction | `SM_Chr_Attach_FaceShield_Plastic_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FaceShield_Plastic_01.fbx` |
| Construction | `SM_Chr_Attach_FaceShield_Plastic_Glass_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FaceShield_Plastic_Glass_01.fbx` |
| Construction | `SM_Chr_Attach_FilterMask_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FilterMask_01.fbx` |
| Construction | `SM_Chr_Attach_Goatee_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Goatee_01.fbx` |
| Construction | `SM_Chr_Attach_Goggles_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Goggles_01.fbx` |
| Construction | `SM_Chr_Attach_Goggles_OnHead_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Goggles_OnHead_01.fbx` |
| Construction | `SM_Chr_Attach_Hat_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Hat_01.fbx` |
| Construction | `SM_Chr_Attach_ID_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_ID_01.fbx` |
| Construction | `SM_Chr_Attach_Mustache_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Mustache_01.fbx` |
| Construction | `SM_Chr_Attach_Pouch_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Pouch_01.fbx` |
| Construction | `SM_Chr_Attach_Pouch_02` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Pouch_02.fbx` |
| Construction | `SM_Chr_Attach_SafteyGlasses_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_SafteyGlasses_01.fbx` |
| Construction | `SM_Chr_Attach_SunGlasses_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_SunGlasses_01.fbx` |
| Construction | `SM_Chr_Attach_WelderMask_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_WelderMask_01.fbx` |
| Construction | `SM_Chr_Attach_WelderMask_Shield_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_WelderMask_Shield_01.fbx` |

## Registered, no part yet (usable by name any time)

| Pack | Model | Part in the game | File in the pack |
|---|---|---|---|
| Construction | `SK_Veh_Cherry_Picker_01` | Other site vehicles (parked props first) | `FBX/SK_Veh_Cherry_Picker_01.fbx` |
| Construction | `SK_Veh_Roller_01` | Other site vehicles (parked props first) | `FBX/SK_Veh_Roller_01.fbx` |
| Construction | `SK_Veh_Telehandler_01` | Other site vehicles (parked props first) | `FBX/SK_Veh_Telehandler_01.fbx` |
| Construction | `SK_Veh_Truck_01_ConcreteMixer` | Other site vehicles (parked props first) | `FBX/SK_Veh_Truck_01_ConcreteMixer.fbx` |
| Construction | `SM_Bld_Portable_Office_02` | Second base look (when you can buy a bigger base) | `FBX/SM_Bld_Portable_Office_02.fbx` |
| Construction | `SM_Bld_Portable_Office_Door_02` | Second base look (when you can buy a bigger base) | `FBX/SM_Bld_Portable_Office_Door_02.fbx` |
| Construction | `SM_Bld_Portable_Office_Glass_02` | Second base look (when you can buy a bigger base) | `FBX/SM_Bld_Portable_Office_Glass_02.fbx` |
| Construction | `SM_Bld_Retainer_Wall_01_Short` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Short.fbx` |
| Construction | `SM_Bld_Retainer_Wall_01_Short_Angled` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Short_Angled.fbx` |
| Construction | `SM_Bld_Retainer_Wall_01_Short_Corner` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Short_Corner.fbx` |
| Construction | `SM_Bld_Retainer_Wall_01_Tall` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Tall.fbx` |
| Construction | `SM_Bld_Retainer_Wall_01_Tall_Angled` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Tall_Angled.fbx` |
| Construction | `SM_Bld_Retainer_Wall_01_Tall_Corner` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Tall_Corner.fbx` |
| Construction | `SM_Bld_Retainer_Wall_02_Short` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Short.fbx` |
| Construction | `SM_Bld_Retainer_Wall_02_Short_Angled` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Short_Angled.fbx` |
| Construction | `SM_Bld_Retainer_Wall_02_Short_Corner` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Short_Corner.fbx` |
| Construction | `SM_Bld_Retainer_Wall_02_Tall` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Tall.fbx` |
| Construction | `SM_Bld_Retainer_Wall_02_Tall_Angled` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Tall_Angled.fbx` |
| Construction | `SM_Bld_Retainer_Wall_02_Tall_Corner` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Tall_Corner.fbx` |
| Construction | `SM_Bld_Retainer_Wall_Stone_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_Stone_01.fbx` |
| Construction | `SM_Bld_Retainer_Wall_Stone_01_End_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_Stone_01_End_01.fbx` |
| Construction | `SM_Bld_Retainer_Wall_Stone_01_End_02` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_Stone_01_End_02.fbx` |
| Construction | `SM_Bld_SmokeStack_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_SmokeStack_01.fbx` |
| Construction | `SM_Bld_WaterTank_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_WaterTank_01.fbx` |
| Construction | `SM_Bld_WaterTank_02` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_WaterTank_02.fbx` |
| Construction | `SM_Bld_WaterTank_03` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_WaterTank_03.fbx` |
| Construction | `SM_Bld_WaterTower_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_WaterTower_01.fbx` |
| Construction | `SM_Env_Bone_Rib_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Bone_Rib_01.fbx` |
| Construction | `SM_Env_Bone_Ribcage_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Bone_Ribcage_01.fbx` |
| Construction | `SM_Env_Bone_Vertebrae_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Bone_Vertebrae_01.fbx` |
| Construction | `SM_Env_DirtRoad_Corner_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_DirtRoad_Corner_01.fbx` |
| Construction | `SM_Env_DirtRoad_Driveway_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_DirtRoad_Driveway_01.fbx` |
| Construction | `SM_Env_DirtRoad_End_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_DirtRoad_End_01.fbx` |
| Construction | `SM_Env_DirtRoad_Straight_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_DirtRoad_Straight_01.fbx` |
| Construction | `SM_Env_Dirt_Dust_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Dust_01.fbx` |
| Construction | `SM_Env_Dirt_Edge_Corner_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Corner_01.fbx` |
| Construction | `SM_Env_Dirt_Edge_Corner_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Corner_02.fbx` |
| Construction | `SM_Env_Dirt_Edge_Ramp_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Ramp_01.fbx` |
| Construction | `SM_Env_Dirt_Edge_Ramp_Road_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Ramp_Road_01.fbx` |
| Construction | `SM_Env_Dirt_Edge_Straight_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Straight_01.fbx` |
| Construction | `SM_Env_Dirt_Hole_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Hole_01.fbx` |
| Construction | `SM_Env_Dirt_Pile_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Pile_01.fbx` |
| Construction | `SM_Env_Dirt_Pile_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Pile_02.fbx` |
| Construction | `SM_Env_Dirt_Pile_03` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Pile_03.fbx` |
| Construction | `SM_Env_Dirt_Pile_04` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Pile_04.fbx` |
| Construction | `SM_Env_Dirt_Rock_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rock_01.fbx` |
| Construction | `SM_Env_Dirt_Rock_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rock_02.fbx` |
| Construction | `SM_Env_Dirt_Rock_03` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rock_03.fbx` |
| Construction | `SM_Env_Dirt_Rock_04` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rock_04.fbx` |
| Construction | `SM_Env_Dirt_Rocks_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rocks_01.fbx` |
| Construction | `SM_Env_Dirt_Rocks_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rocks_02.fbx` |
| Construction | `SM_Env_Dirt_Rocks_03` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rocks_03.fbx` |
| Construction | `SM_Env_Dirt_Rocks_04` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rocks_04.fbx` |
| Construction | `SM_Env_Dirt_Round_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Round_01.fbx` |
| Construction | `SM_Env_Dirt_Round_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Round_02.fbx` |
| Construction | `SM_Env_Dirt_Slope_Corner_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Slope_Corner_01.fbx` |
| Construction | `SM_Env_Dirt_Slope_Straight_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Slope_Straight_01.fbx` |
| Construction | `SM_Env_Dirt_Square_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Square_01.fbx` |
| Construction | `SM_Env_Dirt_Square_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Square_02.fbx` |
| Construction | `SM_Env_Sidewalk_Driveway_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Sidewalk_Driveway_01.fbx` |
| Construction | `SM_Env_Sidewalk_Driveway_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Sidewalk_Driveway_02.fbx` |
| Construction | `SM_Generic_CloudRing_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_CloudRing_01.fbx` |
| Construction | `SM_Generic_Cloud_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Cloud_01.fbx` |
| Construction | `SM_Generic_Cloud_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Cloud_02.fbx` |
| Construction | `SM_Generic_Cloud_03` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Cloud_03.fbx` |
| Construction | `SM_Generic_Cloud_04` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Cloud_04.fbx` |
| Construction | `SM_Generic_Grass_Patch_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Grass_Patch_01.fbx` |
| Construction | `SM_Generic_Grass_Patch_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Grass_Patch_02.fbx` |
| Construction | `SM_Generic_Grass_Patch_03` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Grass_Patch_03.fbx` |
| Construction | `SM_Generic_Ground_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Ground_01.fbx` |
| Construction | `SM_Generic_Ground_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Ground_02.fbx` |
| Construction | `SM_Generic_Ground_03` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Ground_03.fbx` |
| Construction | `SM_Generic_Small_Rocks_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Small_Rocks_01.fbx` |
| Construction | `SM_Generic_Small_Rocks_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Small_Rocks_02.fbx` |
| Construction | `SM_Generic_TreeDead_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_TreeDead_01.fbx` |
| Construction | `SM_Generic_TreeStump_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_TreeStump_01.fbx` |
| Construction | `SM_Generic_Tree_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Tree_01.fbx` |
| Construction | `SM_Generic_Tree_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Tree_02.fbx` |
| Construction | `SM_Generic_Tree_03` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Tree_03.fbx` |
| Construction | `SM_Generic_Tree_04` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Tree_04.fbx` |
| Construction | `SM_Generic_Water_Plane_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Water_Plane_01.fbx` |
| Construction | `SM_Generic_Water_Plane_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Water_Plane_02.fbx` |
| Construction | `SM_Item_Battery_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Battery_01.fbx` |
| Construction | `SM_Item_Battery_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Battery_02.fbx` |
| Construction | `SM_Item_Chisel_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Chisel_01.fbx` |
| Construction | `SM_Item_Crowbar_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Crowbar_01.fbx` |
| Construction | `SM_Item_Handsaw_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Handsaw_01.fbx` |
| Construction | `SM_Item_Handsaw_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Handsaw_02.fbx` |
| Construction | `SM_Item_Nail_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_01.fbx` |
| Construction | `SM_Item_Nail_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_02.fbx` |
| Construction | `SM_Item_Nail_03` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_03.fbx` |
| Construction | `SM_Item_Nail_04` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_04.fbx` |
| Construction | `SM_Item_Nail_05` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_05.fbx` |
| Construction | `SM_Item_Nail_06` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_06.fbx` |
| Construction | `SM_Item_Nail_07` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_07.fbx` |
| Construction | `SM_Item_Nail_08` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_08.fbx` |
| Construction | `SM_Item_Nail_09` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_09.fbx` |
| Construction | `SM_Item_Paint_Brush_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Brush_01.fbx` |
| Construction | `SM_Item_Paint_Brush_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Brush_02.fbx` |
| Construction | `SM_Item_Paint_Roller_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Roller_01.fbx` |
| Construction | `SM_Item_Paint_Roller_01_Brush` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Roller_01_Brush.fbx` |
| Construction | `SM_Item_Paint_Roller_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Roller_02.fbx` |
| Construction | `SM_Item_Paint_Roller_02_Brush` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Roller_02_Brush.fbx` |
| Construction | `SM_Item_Pencil_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pencil_01.fbx` |
| Construction | `SM_Item_Pencil_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pencil_02.fbx` |
| Construction | `SM_Item_Pipe_Wrench_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pipe_Wrench_01.fbx` |
| Construction | `SM_Item_Pliers_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pliers_01.fbx` |
| Construction | `SM_Item_Pliers_01_1` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pliers_01_1.fbx` |
| Construction | `SM_Item_Prybar_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Prybar_01.fbx` |
| Construction | `SM_Item_Screw_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_01.fbx` |
| Construction | `SM_Item_Screw_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_02.fbx` |
| Construction | `SM_Item_Screw_03` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_03.fbx` |
| Construction | `SM_Item_Screw_04` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_04.fbx` |
| Construction | `SM_Item_Screw_Driver_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_Driver_01.fbx` |
| Construction | `SM_Item_Spirit_Level_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Spirit_Level_01.fbx` |
| Construction | `SM_Item_SprayCan_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_SprayCan_01.fbx` |
| Construction | `SM_Item_SprayCan_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_SprayCan_02.fbx` |
| Construction | `SM_Item_Square_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Square_01.fbx` |
| Construction | `SM_Item_Tape_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Tape_01.fbx` |
| Construction | `SM_Item_Tape_Measure_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Tape_Measure_01.fbx` |
| Construction | `SM_Item_Tape_Measure_01_Tape` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Tape_Measure_01_Tape.fbx` |
| Construction | `SM_Item_ToiletRoll_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_ToiletRoll_01.fbx` |
| Construction | `SM_Item_Trowel_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Trowel_01.fbx` |
| Construction | `SM_Item_Trowel_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Trowel_02.fbx` |
| Construction | `SM_Item_Wrench_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Wrench_01.fbx` |
| Construction | `SM_Item_Wrench_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Wrench_02.fbx` |
| Construction | `SM_Prop_Anvil_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Anvil_01.fbx` |
| Construction | `SM_Prop_BarrelStack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_BarrelStack_01.fbx` |
| Construction | `SM_Prop_BarrelStack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_BarrelStack_02.fbx` |
| Construction | `SM_Prop_BarrelStack_03_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_BarrelStack_03_Tarp.fbx` |
| Construction | `SM_Prop_Barrel_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_01.fbx` |
| Construction | `SM_Prop_Barrel_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_02.fbx` |
| Construction | `SM_Prop_Barrel_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_03.fbx` |
| Construction | `SM_Prop_Barrel_Coloured_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Coloured_01.fbx` |
| Construction | `SM_Prop_Barrel_Oil_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Oil_01.fbx` |
| Construction | `SM_Prop_Barrel_Oil_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Oil_01_Handle.fbx` |
| Construction | `SM_Prop_Barrel_Oil_01_Pump` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Oil_01_Pump.fbx` |
| Construction | `SM_Prop_Barrel_Trash_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Trash_01.fbx` |
| Construction | `SM_Prop_Barrel_Water_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Water_01.fbx` |
| Construction | `SM_Prop_Barricade_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barricade_01.fbx` |
| Construction | `SM_Prop_Barricade_Concrete_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barricade_Concrete_01.fbx` |
| Construction | `SM_Prop_Battery_Charger_Dual_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Dual_01.fbx` |
| Construction | `SM_Prop_Battery_Charger_Dual_01_1` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Dual_01_1.fbx` |
| Construction | `SM_Prop_Battery_Charger_Dual_01_2` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Dual_01_2.fbx` |
| Construction | `SM_Prop_Battery_Charger_Single_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Single_01.fbx` |
| Construction | `SM_Prop_Battery_Charger_Single_01_Battery` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Single_01_Battery.fbx` |
| Construction | `SM_Prop_Beam_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Beam_01.fbx` |
| Construction | `SM_Prop_Beam_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Beam_Stack_01.fbx` |
| Construction | `SM_Prop_Brick_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_01.fbx` |
| Construction | `SM_Prop_Brick_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_02.fbx` |
| Construction | `SM_Prop_Brick_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_03.fbx` |
| Construction | `SM_Prop_Brick_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_Stack_01.fbx` |
| Construction | `SM_Prop_Brick_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_Stack_02.fbx` |
| Construction | `SM_Prop_Brick_Stack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_Stack_03.fbx` |
| Construction | `SM_Prop_Brick_Stack_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_Stack_04.fbx` |
| Construction | `SM_Prop_CarBattery_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CarBattery_01.fbx` |
| Construction | `SM_Prop_CardboardBox_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_01.fbx` |
| Construction | `SM_Prop_CardboardBox_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_02.fbx` |
| Construction | `SM_Prop_CardboardBox_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_03.fbx` |
| Construction | `SM_Prop_CardboardBox_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_04.fbx` |
| Construction | `SM_Prop_CardboardBox_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_05.fbx` |
| Construction | `SM_Prop_CardboardBox_06` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_06.fbx` |
| Construction | `SM_Prop_CardboardBox_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_Stack_01.fbx` |
| Construction | `SM_Prop_CardboardBox_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_Stack_02.fbx` |
| Construction | `SM_Prop_CardboardBox_Stack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_Stack_03.fbx` |
| Construction | `SM_Prop_CardboardBox_Stack_03_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_Stack_03_Tarp.fbx` |
| Construction | `SM_Prop_Chair_Metal_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Chair_Metal_01.fbx` |
| Construction | `SM_Prop_Chair_Plastic_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Chair_Plastic_01.fbx` |
| Construction | `SM_Prop_Cinderblock_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Cinderblock_01.fbx` |
| Construction | `SM_Prop_Compactor_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Compactor_01.fbx` |
| Construction | `SM_Prop_Compactor_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Compactor_02.fbx` |
| Construction | `SM_Prop_Compressor_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Compressor_01.fbx` |
| Construction | `SM_Prop_ConcreteBag_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ConcreteBag_01.fbx` |
| Construction | `SM_Prop_ConcreteBag_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ConcreteBag_Stack_01.fbx` |
| Construction | `SM_Prop_ConcreteBag_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ConcreteBag_Stack_02.fbx` |
| Construction | `SM_Prop_ConcreteBag_Stack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ConcreteBag_Stack_03.fbx` |
| Construction | `SM_Prop_Concrete_Mixer_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Mixer_01.fbx` |
| Construction | `SM_Prop_Concrete_Mixer_01_Bowl` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Mixer_01_Bowl.fbx` |
| Construction | `SM_Prop_Concrete_Mixer_01_Wheel` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Mixer_01_Wheel.fbx` |
| Construction | `SM_Prop_Concrete_Slab_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_01.fbx` |
| Construction | `SM_Prop_Concrete_Slab_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_02.fbx` |
| Construction | `SM_Prop_Concrete_Slab_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_03.fbx` |
| Construction | `SM_Prop_Concrete_Slab_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_04.fbx` |
| Construction | `SM_Prop_Concrete_Slab_Pile_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_Pile_01.fbx` |
| Construction | `SM_Prop_Concrete_Slab_Pile_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_Pile_02.fbx` |
| Construction | `SM_Prop_Concrete_Slab_Pile_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_Pile_02_Tarp.fbx` |
| Construction | `SM_Prop_Concrete_Slab_Pile_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_Pile_03.fbx` |
| Construction | `SM_Prop_Construction_Blocks_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Construction_Blocks_01.fbx` |
| Construction | `SM_Prop_Construction_Blocks_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Construction_Blocks_02.fbx` |
| Construction | `SM_Prop_Construction_Blocks_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Construction_Blocks_03.fbx` |
| Construction | `SM_Prop_Crane_Section_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crane_Section_01.fbx` |
| Construction | `SM_Prop_Crate_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_01.fbx` |
| Construction | `SM_Prop_Crate_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_02.fbx` |
| Construction | `SM_Prop_Crate_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_03.fbx` |
| Construction | `SM_Prop_Crate_Large_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_Large_01.fbx` |
| Construction | `SM_Prop_Crate_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_Stack_01.fbx` |
| Construction | `SM_Prop_Crate_Stack_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_Stack_02_Tarp.fbx` |
| Construction | `SM_Prop_Drill_Bit_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drill_Bit_01.fbx` |
| Construction | `SM_Prop_Drill_Bit_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drill_Bit_02.fbx` |
| Construction | `SM_Prop_Drop_Saw_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drop_Saw_01.fbx` |
| Construction | `SM_Prop_Drop_Saw_01_Blade` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drop_Saw_01_Blade.fbx` |
| Construction | `SM_Prop_Drop_Saw_01_Saw` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drop_Saw_01_Saw.fbx` |
| Construction | `SM_Prop_Drop_Saw_01_Slide` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drop_Saw_01_Slide.fbx` |
| Construction | `SM_Prop_Elevator_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_01.fbx` |
| Construction | `SM_Prop_Elevator_01_Mesh` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_01_Mesh.fbx` |
| Construction | `SM_Prop_Elevator_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_02.fbx` |
| Construction | `SM_Prop_Elevator_Door_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_Door_02.fbx` |
| Construction | `SM_Prop_Elevator_Frame_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_Frame_01.fbx` |
| Construction | `SM_Prop_Elevator_Frame_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_Frame_02.fbx` |
| Construction | `SM_Prop_Fence_Concrete_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_Concrete_01.fbx` |
| Construction | `SM_Prop_Fence_Concrete_Pillar_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_Concrete_Pillar_01.fbx` |
| Construction | `SM_Prop_Fence_MetalSheet_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_MetalSheet_01.fbx` |
| Construction | `SM_Prop_Fence_MetalSheet_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_MetalSheet_02.fbx` |
| Construction | `SM_Prop_Fence_MetalSheet_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_MetalSheet_03.fbx` |
| Construction | `SM_Prop_Fuel_Tank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fuel_Tank_01.fbx` |
| Construction | `SM_Prop_Fuel_Tank_01_Base_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fuel_Tank_01_Base_01.fbx` |
| Construction | `SM_Prop_GasCan_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_GasCan_01.fbx` |
| Construction | `SM_Prop_Generator_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Generator_01.fbx` |
| Construction | `SM_Prop_Generator_Large_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Generator_Large_01.fbx` |
| Construction | `SM_Prop_Generator_Small_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Generator_Small_01.fbx` |
| Construction | `SM_Prop_I_Beam_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_I_Beam_01.fbx` |
| Construction | `SM_Prop_I_Beam_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_I_Beam_02.fbx` |
| Construction | `SM_Prop_Iron_Sheet_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Iron_Sheet_01.fbx` |
| Construction | `SM_Prop_Iron_Sheet_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Iron_Sheet_02.fbx` |
| Construction | `SM_Prop_Junk_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_01.fbx` |
| Construction | `SM_Prop_Junk_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_02.fbx` |
| Construction | `SM_Prop_Junk_Stack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_03.fbx` |
| Construction | `SM_Prop_Junk_Stack_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_04.fbx` |
| Construction | `SM_Prop_Junk_Stack_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_05.fbx` |
| Construction | `SM_Prop_Junk_Stack_06` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_06.fbx` |
| Construction | `SM_Prop_Junk_Stack_07` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_07.fbx` |
| Construction | `SM_Prop_Junk_Stack_08` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_08.fbx` |
| Construction | `SM_Prop_Ladder_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_01.fbx` |
| Construction | `SM_Prop_Ladder_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_02.fbx` |
| Construction | `SM_Prop_Ladder_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_03.fbx` |
| Construction | `SM_Prop_Ladder_Extender_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Extender_01.fbx` |
| Construction | `SM_Prop_Ladder_Extender_Slide_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Extender_Slide_01.fbx` |
| Construction | `SM_Prop_Ladder_Folding_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Folding_01.fbx` |
| Construction | `SM_Prop_Ladder_Folding_Legs_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Folding_Legs_01.fbx` |
| Construction | `SM_Prop_Ladder_Small_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Small_01.fbx` |
| Construction | `SM_Prop_Ladder_Small_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Small_02.fbx` |
| Construction | `SM_Prop_Ladder_Small_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Small_03.fbx` |
| Construction | `SM_Prop_Ladder_Small_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Small_04.fbx` |
| Construction | `SM_Prop_Light_Portable_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Light_Portable_01.fbx` |
| Construction | `SM_Prop_Light_Portable_Lights_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Light_Portable_Lights_01.fbx` |
| Construction | `SM_Prop_Light_Portable_Pole_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Light_Portable_Pole_01.fbx` |
| Construction | `SM_Prop_Paint_Bucket_Closed_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Bucket_Closed_01.fbx` |
| Construction | `SM_Prop_Paint_Bucket_Closed_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Bucket_Closed_01_Handle.fbx` |
| Construction | `SM_Prop_Paint_Bucket_Open_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Bucket_Open_01.fbx` |
| Construction | `SM_Prop_Paint_Bucket_Open_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Bucket_Open_01_Handle.fbx` |
| Construction | `SM_Prop_Paint_Can_Closed_Alt_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Alt_01.fbx` |
| Construction | `SM_Prop_Paint_Can_Closed_Alt_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Alt_01_Handle.fbx` |
| Construction | `SM_Prop_Paint_Can_Closed_Alt_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Alt_02.fbx` |
| Construction | `SM_Prop_Paint_Can_Closed_Alt_02_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Alt_02_Handle.fbx` |
| Construction | `SM_Prop_Paint_Can_Closed_Black_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Black_01.fbx` |
| Construction | `SM_Prop_Paint_Can_Closed_Black_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Black_01_Handle.fbx` |
| Construction | `SM_Prop_Paint_Can_Closed_White_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_White_01.fbx` |
| Construction | `SM_Prop_Paint_Can_Closed_White_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_White_01_Handle.fbx` |
| Construction | `SM_Prop_Paint_Can_Open_Alt_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Alt_01.fbx` |
| Construction | `SM_Prop_Paint_Can_Open_Alt_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Alt_01_Handle.fbx` |
| Construction | `SM_Prop_Paint_Can_Open_Alt_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Alt_02.fbx` |
| Construction | `SM_Prop_Paint_Can_Open_Alt_02_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Alt_02_Handle.fbx` |
| Construction | `SM_Prop_Paint_Can_Open_Black_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Black_01.fbx` |
| Construction | `SM_Prop_Paint_Can_Open_Black_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Black_01_Handle.fbx` |
| Construction | `SM_Prop_Paint_Can_Open_White_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_White_01.fbx` |
| Construction | `SM_Prop_Paint_Can_Open_White_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_White_01_Handle.fbx` |
| Construction | `SM_Prop_Paint_Tray_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Tray_01.fbx` |
| Construction | `SM_Prop_Paint_Tray_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Tray_02.fbx` |
| Construction | `SM_Prop_PalletStack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PalletStack_01.fbx` |
| Construction | `SM_Prop_PalletStack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PalletStack_02.fbx` |
| Construction | `SM_Prop_Pipe_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_01.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_01.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_02.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Huge_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Huge_01.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Huge_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Huge_02.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Huge_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Huge_03.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Huge_Corner_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Huge_Corner_01.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Large_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Large_01.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Large_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Large_02.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Large_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Large_03.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Large_Corner_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Large_Corner_01.fbx` |
| Construction | `SM_Prop_Pipe_Concrete_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Stack_01.fbx` |
| Construction | `SM_Prop_Pipe_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Stack_01.fbx` |
| Construction | `SM_Prop_Pipe_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Stack_02.fbx` |
| Construction | `SM_Prop_Plank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_01.fbx` |
| Construction | `SM_Prop_Plank_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_02.fbx` |
| Construction | `SM_Prop_Plank_Long_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_Long_01.fbx` |
| Construction | `SM_Prop_Plank_Long_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_Long_Stack_01.fbx` |
| Construction | `SM_Prop_Plank_Long_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_Long_Stack_02.fbx` |
| Construction | `SM_Prop_Plans_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_02.fbx` |
| Construction | `SM_Prop_Plans_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_03.fbx` |
| Construction | `SM_Prop_Plans_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_04.fbx` |
| Construction | `SM_Prop_Plans_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_05.fbx` |
| Construction | `SM_Prop_Plans_06` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_06.fbx` |
| Construction | `SM_Prop_Plans_07` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_07.fbx` |
| Construction | `SM_Prop_Plans_08` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_08.fbx` |
| Construction | `SM_Prop_Plans_09` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_09.fbx` |
| Construction | `SM_Prop_Plans_10` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_10.fbx` |
| Construction | `SM_Prop_Plant_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plant_01.fbx` |
| Construction | `SM_Prop_Plant_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plant_02.fbx` |
| Construction | `SM_Prop_Plastic_Pipe_Spool_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plastic_Pipe_Spool_01.fbx` |
| Construction | `SM_Prop_Plywood_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plywood_01.fbx` |
| Construction | `SM_Prop_Plywood_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plywood_Stack_01.fbx` |
| Construction | `SM_Prop_Plywood_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plywood_Stack_02.fbx` |
| Construction | `SM_Prop_Portable_Saw_Stand_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Portable_Saw_Stand_01.fbx` |
| Construction | `SM_Prop_Portable_Saw_Stand_01_Roller_1` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Portable_Saw_Stand_01_Roller_1.fbx` |
| Construction | `SM_Prop_Portable_Saw_Stand_01_Roller_2` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Portable_Saw_Stand_01_Roller_2.fbx` |
| Construction | `SM_Prop_Poster_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_01.fbx` |
| Construction | `SM_Prop_Poster_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_02.fbx` |
| Construction | `SM_Prop_Poster_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_03.fbx` |
| Construction | `SM_Prop_Poster_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_04.fbx` |
| Construction | `SM_Prop_Poster_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_05.fbx` |
| Construction | `SM_Prop_Poster_06` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_06.fbx` |
| Construction | `SM_Prop_Poster_07` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_07.fbx` |
| Construction | `SM_Prop_PowerBoxes_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PowerBoxes_01.fbx` |
| Construction | `SM_Prop_PowerBoxes_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PowerBoxes_02.fbx` |
| Construction | `SM_Prop_PowerBoxes_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PowerBoxes_03.fbx` |
| Construction | `SM_Prop_Powercable_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_01.fbx` |
| Construction | `SM_Prop_Powercable_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_02.fbx` |
| Construction | `SM_Prop_Powercable_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_03.fbx` |
| Construction | `SM_Prop_Powercable_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_04.fbx` |
| Construction | `SM_Prop_Powercable_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_05.fbx` |
| Construction | `SM_Prop_Propane_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Propane_01.fbx` |
| Construction | `SM_Prop_Propane_Tall_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Propane_Tall_02.fbx` |
| Construction | `SM_Prop_Rebar_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rebar_Stack_01.fbx` |
| Construction | `SM_Prop_Rebar_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rebar_Stack_02.fbx` |
| Construction | `SM_Prop_RoadSign_Bag_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_RoadSign_Bag_01.fbx` |
| Construction | `SM_Prop_Roadblock_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roadblock_01.fbx` |
| Construction | `SM_Prop_Roadblock_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roadblock_02.fbx` |
| Construction | `SM_Prop_Roadblock_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roadblock_03.fbx` |
| Construction | `SM_Prop_Roller_Stand_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roller_Stand_01.fbx` |
| Construction | `SM_Prop_Roller_Stand_01_Roller` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roller_Stand_01_Roller.fbx` |
| Construction | `SM_Prop_Roller_Track_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roller_Track_01.fbx` |
| Construction | `SM_Prop_RubbishBin_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_RubbishBin_01.fbx` |
| Construction | `SM_Prop_RubbishBin_01_Lid` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_RubbishBin_01_Lid.fbx` |
| Construction | `SM_Prop_Rubbish_Chute_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Chute_01.fbx` |
| Construction | `SM_Prop_Rubbish_Chute_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Chute_02.fbx` |
| Construction | `SM_Prop_Rubbish_Papers_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Papers_01.fbx` |
| Construction | `SM_Prop_Rubbish_Papers_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Papers_02.fbx` |
| Construction | `SM_Prop_Rubbish_Papers_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Papers_03.fbx` |
| Construction | `SM_Prop_Saw_Horse_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Saw_Horse_01.fbx` |
| Construction | `SM_Prop_Sawhorse_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Sawhorse_01.fbx` |
| Construction | `SM_Prop_Scaffold_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_01.fbx` |
| Construction | `SM_Prop_Scaffold_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_02.fbx` |
| Construction | `SM_Prop_Scaffold_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_03.fbx` |
| Construction | `SM_Prop_Scaffold_Base_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Base_01.fbx` |
| Construction | `SM_Prop_Scaffold_Ladder_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Ladder_01.fbx` |
| Construction | `SM_Prop_Scaffold_Preset_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Preset_01.fbx` |
| Construction | `SM_Prop_Scaffold_Preset_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Preset_02_Tarp.fbx` |
| Construction | `SM_Prop_Scaffold_Ramp_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Ramp_01.fbx` |
| Construction | `SM_Prop_Scaffold_Ramp_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Ramp_02.fbx` |
| Construction | `SM_Prop_Scaffold_Stackable_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Stackable_01.fbx` |
| Construction | `SM_Prop_Scaffold_Stackable_01_Tarp_1` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Stackable_01_Tarp_1.fbx` |
| Construction | `SM_Prop_Scaffold_Stackable_01_Tarp_2` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Stackable_01_Tarp_2.fbx` |
| Construction | `SM_Prop_Shelter_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Shelter_01.fbx` |
| Construction | `SM_Prop_Shipping_Container_01` | Storage container, later a bigger base | `FBX/SM_Prop_Shipping_Container_01.fbx` |
| Construction | `SM_Prop_Shipping_Container_Small_01` | Storage container, later a bigger base | `FBX/SM_Prop_Shipping_Container_Small_01.fbx` |
| Construction | `SM_Prop_Skip_01_Lid` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_01_Lid.fbx` |
| Construction | `SM_Prop_Skip_Large_01_Insert_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_01_Insert_01.fbx` |
| Construction | `SM_Prop_Skip_Large_01_Insert_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_01_Insert_02.fbx` |
| Construction | `SM_Prop_Skip_Large_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_02.fbx` |
| Construction | `SM_Prop_Skip_Large_02_Insert_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_02_Insert_01.fbx` |
| Construction | `SM_Prop_Skip_Large_02_Insert_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_02_Insert_02.fbx` |
| Construction | `SM_Prop_Skip_Large_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_02_Tarp.fbx` |
| Construction | `SM_Prop_Skip_Large_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_03.fbx` |
| Construction | `SM_Prop_Skip_Large_03_Door` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_03_Door.fbx` |
| Construction | `SM_Prop_Skip_Large_03_Insert_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_03_Insert_01.fbx` |
| Construction | `SM_Prop_Slatbox_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Slatbox_01.fbx` |
| Construction | `SM_Prop_Slatbox_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Slatbox_02.fbx` |
| Construction | `SM_Prop_Spade_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Spade_01.fbx` |
| Construction | `SM_Prop_Spotlight_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Spotlight_01.fbx` |
| Construction | `SM_Prop_StorageShelf_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_01.fbx` |
| Construction | `SM_Prop_StorageShelf_Large_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Large_01.fbx` |
| Construction | `SM_Prop_StorageShelf_Large_Pipe_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Large_Pipe_01.fbx` |
| Construction | `SM_Prop_StorageShelf_Large_Pipe_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Large_Pipe_02_Tarp.fbx` |
| Construction | `SM_Prop_StorageShelf_Large_Plank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Large_Plank_01.fbx` |
| Construction | `SM_Prop_StorageShelf_Pipes_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Pipes_01.fbx` |
| Construction | `SM_Prop_StorageShelf_Plank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Plank_01.fbx` |
| Construction | `SM_Prop_SupportBeam_Extender_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_SupportBeam_Extender_01.fbx` |
| Construction | `SM_Prop_SupportBeam_Extender_Slide_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_SupportBeam_Extender_Slide_01.fbx` |
| Construction | `SM_Prop_Survey_Tool_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Survey_Tool_01.fbx` |
| Construction | `SM_Prop_Table_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Table_02.fbx` |
| Construction | `SM_Prop_Table_Saw_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Table_Saw_01.fbx` |
| Construction | `SM_Prop_Table_Saw_01_Blade` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Table_Saw_01_Blade.fbx` |
| Construction | `SM_Prop_Table_Saw_01_Guide` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Table_Saw_01_Guide.fbx` |
| Construction | `SM_Prop_Tarp_Generic_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_01.fbx` |
| Construction | `SM_Prop_Tarp_Generic_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_02.fbx` |
| Construction | `SM_Prop_Tarp_Generic_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_03.fbx` |
| Construction | `SM_Prop_Tarp_Generic_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_04.fbx` |
| Construction | `SM_Prop_Tarp_Generic_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_05.fbx` |
| Construction | `SM_Prop_Tile_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tile_Stack_01.fbx` |
| Construction | `SM_Prop_Tile_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tile_Stack_02.fbx` |
| Construction | `SM_Prop_TireStack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TireStack_01.fbx` |
| Construction | `SM_Prop_TireStack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TireStack_02.fbx` |
| Construction | `SM_Prop_TireStack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TireStack_03.fbx` |
| Construction | `SM_Prop_Tire_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tire_01.fbx` |
| Construction | `SM_Prop_Toilet_Bucket_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Toilet_Bucket_01.fbx` |
| Construction | `SM_Prop_Toilet_Bucket_Lid_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Toilet_Bucket_Lid_01.fbx` |
| Construction | `SM_Prop_ToolBox_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ToolBox_01.fbx` |
| Construction | `SM_Prop_ToolBox_Lid_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ToolBox_Lid_01.fbx` |
| Construction | `SM_Prop_Tool_Bucket_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tool_Bucket_01.fbx` |
| Construction | `SM_Prop_Tractor_Tire_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tractor_Tire_01.fbx` |
| Construction | `SM_Prop_TrafficLight_Directional_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TrafficLight_Directional_01.fbx` |
| Construction | `SM_Prop_Traffic_Barrel_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Traffic_Barrel_01.fbx` |
| Construction | `SM_Prop_Traffic_Barrel_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Traffic_Barrel_02.fbx` |
| Construction | `SM_Prop_TrashBag_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TrashBag_01.fbx` |
| Construction | `SM_Prop_TrashBag_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TrashBag_02.fbx` |
| Construction | `SM_Prop_Trestle_Table_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Trestle_Table_01.fbx` |
| Construction | `SM_Prop_Vice_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Vice_01.fbx` |
| Construction | `SM_Prop_Watertank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Watertank_01.fbx` |
| Construction | `SM_Prop_Wirespool_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wirespool_01.fbx` |
| Construction | `SM_Prop_Wirespool_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wirespool_02.fbx` |
| Construction | `SM_Prop_Wirespool_Small_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wirespool_Small_01.fbx` |
| Construction | `SM_Prop_Wood_Frame_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Frame_01.fbx` |
| Construction | `SM_Prop_Wood_Frame_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Frame_02.fbx` |
| Construction | `SM_Prop_Wood_Frame_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Frame_03.fbx` |
| Construction | `SM_Prop_Wood_Walkway_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Walkway_01.fbx` |
| Construction | `SM_Prop_Wood_Walkway_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Walkway_02.fbx` |
| Construction | `SM_Prop_Wooden_Table_Top_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wooden_Table_Top_01.fbx` |
| Construction | `SM_Tool_Battery_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Battery_01.fbx` |
| Construction | `SM_Tool_Battery_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Battery_02.fbx` |
| Construction | `SM_Tool_Battery_03` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Battery_03.fbx` |
| Construction | `SM_Tool_BoxCutter_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_BoxCutter_01.fbx` |
| Construction | `SM_Tool_BoxCutter_Blade_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_BoxCutter_Blade_01.fbx` |
| Construction | `SM_Tool_Buffer_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Buffer_01.fbx` |
| Construction | `SM_Tool_Buffer_01_Battery` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Buffer_01_Battery.fbx` |
| Construction | `SM_Tool_Buffer_01_Disk` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Buffer_01_Disk.fbx` |
| Construction | `SM_Tool_Buffer_01_Trigger` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Buffer_01_Trigger.fbx` |
| Construction | `SM_Tool_Chisel_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Chisel_01.fbx` |
| Construction | `SM_Tool_Impact_Driver_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Impact_Driver_01.fbx` |
| Construction | `SM_Tool_Impact_Driver_01_Battery` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Impact_Driver_01_Battery.fbx` |
| Construction | `SM_Tool_Impact_Driver_01_Trigger` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Impact_Driver_01_Trigger.fbx` |
| Construction | `SM_Tool_Nailgun_Trigger_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Nailgun_Trigger_01.fbx` |
| Construction | `SM_Tool_Orbital_Sander_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Orbital_Sander_01.fbx` |
| Construction | `SM_Tool_Orbital_Sander_01_Battery` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Orbital_Sander_01_Battery.fbx` |
| Construction | `SM_Tool_Paint_Brush_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Brush_01.fbx` |
| Construction | `SM_Tool_Paint_Brush_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Brush_02.fbx` |
| Construction | `SM_Tool_Paint_Roller_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Roller_01.fbx` |
| Construction | `SM_Tool_Paint_Roller_01_Brush` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Roller_01_Brush.fbx` |
| Construction | `SM_Tool_Paint_Roller_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Roller_02.fbx` |
| Construction | `SM_Tool_Paint_Roller_02_Brush` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Roller_02_Brush.fbx` |
| Construction | `SM_Tool_Pipe_Wrench_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Pipe_Wrench_01.fbx` |
| Construction | `SM_Tool_Pliers_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Pliers_01.fbx` |
| Construction | `SM_Tool_Pliers_01_1` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Pliers_01_1.fbx` |
| Construction | `SM_Tool_Screw_Driver_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Screw_Driver_01.fbx` |
| Construction | `SM_Tool_Spirit_Level_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Spirit_Level_01.fbx` |
| Construction | `SM_Tool_Square_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Square_01.fbx` |
| Construction | `SM_Tool_Tape_Measure_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Tape_Measure_01.fbx` |
| Construction | `SM_Tool_Tape_Measure_01_Tape` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Tape_Measure_01_Tape.fbx` |
| Construction | `SM_Tool_Tool_Nailgun_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Tool_Nailgun_01.fbx` |
| Construction | `SM_Tool_Trowel_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Trowel_01.fbx` |
| Construction | `SM_Tool_Trowel_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Trowel_02.fbx` |
| Construction | `SM_Tool_Wirecutter_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Wirecutter_01.fbx` |
| Construction | `SM_Tool_Wrench_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Wrench_01.fbx` |
| Construction | `SM_Tool_Wrench_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Wrench_02.fbx` |
| Office | `Character` | No part yet | `FBX/Character.fbx` |
| Office | `SK_Chr_Boss_Female_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Boss_Female_01.fbx` |
| Office | `SK_Chr_Boss_Male_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Boss_Male_01.fbx` |
| Office | `SK_Chr_Business_Female_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Business_Female_01.fbx` |
| Office | `SK_Chr_Business_Female_02` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Business_Female_02.fbx` |
| Office | `SK_Chr_Business_Female_03` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Business_Female_03.fbx` |
| Office | `SK_Chr_Business_Female_04` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Business_Female_04.fbx` |
| Office | `SK_Chr_Business_Male_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Business_Male_01.fbx` |
| Office | `SK_Chr_Business_Male_02` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Business_Male_02.fbx` |
| Office | `SK_Chr_Business_Male_03` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Business_Male_03.fbx` |
| Office | `SK_Chr_Business_Male_04` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Business_Male_04.fbx` |
| Office | `SK_Chr_Cleaner_Female_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Cleaner_Female_01.fbx` |
| Office | `SK_Chr_Cleaner_Male_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Cleaner_Male_01.fbx` |
| Office | `SK_Chr_Developer_Female_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Developer_Female_01.fbx` |
| Office | `SK_Chr_Developer_Female_02` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Developer_Female_02.fbx` |
| Office | `SK_Chr_Developer_Male_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Developer_Male_01.fbx` |
| Office | `SK_Chr_Developer_Male_02` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Developer_Male_02.fbx` |
| Office | `SK_Chr_Security_Female_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Security_Female_01.fbx` |
| Office | `SK_Chr_Security_Male_01` | People (neighbours, office workers): scenery later | `Characters/SK_Chr_Security_Male_01.fbx` |
| Office | `SM_Bld_Ceiling_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Ceiling_01.fbx` |
| Office | `SM_Bld_Ceiling_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Ceiling_02.fbx` |
| Office | `SM_Bld_Ceiling_Aircon_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Ceiling_Aircon_01.fbx` |
| Office | `SM_Bld_Ceiling_Panel_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Ceiling_Panel_01.fbx` |
| Office | `SM_Bld_Ceiling_Panel_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Ceiling_Panel_02.fbx` |
| Office | `SM_Bld_Ceiling_Panel_Light_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Ceiling_Panel_Light_01.fbx` |
| Office | `SM_Bld_Ceiling_Panel_Light_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Ceiling_Panel_Light_02.fbx` |
| Office | `SM_Bld_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Door_01.fbx` |
| Office | `SM_Bld_Door_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Door_02.fbx` |
| Office | `SM_Bld_Door_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Door_03.fbx` |
| Office | `SM_Bld_Door_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Door_04.fbx` |
| Office | `SM_Bld_Door_05` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Door_05.fbx` |
| Office | `SM_Bld_Door_Large_01_L` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Door_Large_01_L.fbx` |
| Office | `SM_Bld_Door_Large_01_R` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Door_Large_01_R.fbx` |
| Office | `SM_Bld_Elevator_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Elevator_01.fbx` |
| Office | `SM_Bld_FeatureWall_Slate_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_FeatureWall_Slate_01.fbx` |
| Office | `SM_Bld_FeatureWall_Slate_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_FeatureWall_Slate_02.fbx` |
| Office | `SM_Bld_FeatureWall_Square_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_FeatureWall_Square_01.fbx` |
| Office | `SM_Bld_FeatureWall_Square_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_FeatureWall_Square_02.fbx` |
| Office | `SM_Bld_FeatureWall_Wood_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_FeatureWall_Wood_01.fbx` |
| Office | `SM_Bld_Floor_Carpet_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Floor_Carpet_01.fbx` |
| Office | `SM_Bld_Floor_Concrete_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Floor_Concrete_01.fbx` |
| Office | `SM_Bld_Floor_Grass_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Floor_Grass_01.fbx` |
| Office | `SM_Bld_Floor_Panel_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Floor_Panel_01.fbx` |
| Office | `SM_Bld_Floor_Tiles_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Floor_Tiles_01.fbx` |
| Office | `SM_Bld_Floor_Wood_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Floor_Wood_01.fbx` |
| Office | `SM_Bld_GardenEdge_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_GardenEdge_01.fbx` |
| Office | `SM_Bld_GardenEdge_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_GardenEdge_Corner_01.fbx` |
| Office | `SM_Bld_Pillar_Exterior_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Exterior_01.fbx` |
| Office | `SM_Bld_Pillar_Exterior_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Exterior_02.fbx` |
| Office | `SM_Bld_Pillar_Exterior_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Exterior_03.fbx` |
| Office | `SM_Bld_Pillar_Exterior_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Exterior_04.fbx` |
| Office | `SM_Bld_Pillar_Interior_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Interior_01.fbx` |
| Office | `SM_Bld_Pillar_Interior_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Interior_02.fbx` |
| Office | `SM_Bld_Pillar_Interior_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Interior_03.fbx` |
| Office | `SM_Bld_Pillar_Interior_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Interior_04.fbx` |
| Office | `SM_Bld_Pillar_Metal_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Pillar_Metal_01.fbx` |
| Office | `SM_Bld_Roof_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Roof_01.fbx` |
| Office | `SM_Bld_Roof_Side_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Roof_Side_01.fbx` |
| Office | `SM_Bld_Roof_Side_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Roof_Side_02.fbx` |
| Office | `SM_Bld_Roof_Side_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Roof_Side_Corner_01.fbx` |
| Office | `SM_Bld_Stairs_Carpet_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Carpet_01.fbx` |
| Office | `SM_Bld_Stairs_Carpet_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Carpet_02.fbx` |
| Office | `SM_Bld_Stairs_Railing_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Railing_01.fbx` |
| Office | `SM_Bld_Stairs_Railing_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Railing_Corner_01.fbx` |
| Office | `SM_Bld_Stairs_Railing_Corner_Straight_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Railing_Corner_Straight_01.fbx` |
| Office | `SM_Bld_Stairs_Tiles_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Tiles_01.fbx` |
| Office | `SM_Bld_Stairs_Tiles_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Tiles_02.fbx` |
| Office | `SM_Bld_Stairs_Top_Cube_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Top_Cube_01.fbx` |
| Office | `SM_Bld_Stairs_Wood_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Wood_01.fbx` |
| Office | `SM_Bld_Stairs_Wood_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Stairs_Wood_02.fbx` |
| Office | `SM_Bld_Wall_Baseboard_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Baseboard_01.fbx` |
| Office | `SM_Bld_Wall_Baseboard_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Baseboard_Door_01.fbx` |
| Office | `SM_Bld_Wall_Baseboard_Door_Large_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Baseboard_Door_Large_01.fbx` |
| Office | `SM_Bld_Wall_Baseboard_Elevator_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Baseboard_Elevator_01.fbx` |
| Office | `SM_Bld_Wall_Baseboard_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Baseboard_Window_01.fbx` |
| Office | `SM_Bld_Wall_Baseboard_Window_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Baseboard_Window_02.fbx` |
| Office | `SM_Bld_Wall_Baseboard_Window_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Baseboard_Window_03.fbx` |
| Office | `SM_Bld_Wall_Baseboard_Window_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Baseboard_Window_04.fbx` |
| Office | `SM_Bld_Wall_Blank_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Blank_01.fbx` |
| Office | `SM_Bld_Wall_Blank_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Blank_Door_01.fbx` |
| Office | `SM_Bld_Wall_Blank_Door_Large_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Blank_Door_Large_01.fbx` |
| Office | `SM_Bld_Wall_Blank_Elevator_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Blank_Elevator_01.fbx` |
| Office | `SM_Bld_Wall_Blank_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Blank_Window_01.fbx` |
| Office | `SM_Bld_Wall_Blank_Window_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Blank_Window_02.fbx` |
| Office | `SM_Bld_Wall_Blank_Window_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Blank_Window_03.fbx` |
| Office | `SM_Bld_Wall_Blank_Window_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Blank_Window_04.fbx` |
| Office | `SM_Bld_Wall_Brick_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Brick_01.fbx` |
| Office | `SM_Bld_Wall_Brick_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Brick_Door_01.fbx` |
| Office | `SM_Bld_Wall_Brick_Door_Large_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Brick_Door_Large_01.fbx` |
| Office | `SM_Bld_Wall_Brick_Elevator_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Brick_Elevator_01.fbx` |
| Office | `SM_Bld_Wall_Brick_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Brick_Window_01.fbx` |
| Office | `SM_Bld_Wall_Brick_Window_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Brick_Window_02.fbx` |
| Office | `SM_Bld_Wall_Brick_Window_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Brick_Window_03.fbx` |
| Office | `SM_Bld_Wall_Brick_Window_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Brick_Window_04.fbx` |
| Office | `SM_Bld_Wall_Glass_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Door_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Large_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Large_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Large_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Large_Door_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Large_Window_Blinds_Closed_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Large_Window_Blinds_Closed_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Large_Window_Blinds_Down_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Large_Window_Blinds_Down_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Large_Window_Blinds_Open_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Large_Window_Blinds_Open_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Large_Window_Blinds_Up_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Large_Window_Blinds_Up_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Pillar_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Pillar_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Pillar_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Pillar_02.fbx` |
| Office | `SM_Bld_Wall_Glass_Window_Blinds_Closed_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Window_Blinds_Closed_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Window_Blinds_Down_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Window_Blinds_Down_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Window_Blinds_Open_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Window_Blinds_Open_01.fbx` |
| Office | `SM_Bld_Wall_Glass_Window_Blinds_Up_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Glass_Window_Blinds_Up_01.fbx` |
| Office | `SM_Bld_Wall_Trim_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Trim_01.fbx` |
| Office | `SM_Bld_Wall_Trim_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Trim_Door_01.fbx` |
| Office | `SM_Bld_Wall_Trim_Door_Large_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Trim_Door_Large_01.fbx` |
| Office | `SM_Bld_Wall_Trim_Elevator_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Trim_Elevator_01.fbx` |
| Office | `SM_Bld_Wall_Trim_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Trim_Window_01.fbx` |
| Office | `SM_Bld_Wall_Trim_Window_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Trim_Window_02.fbx` |
| Office | `SM_Bld_Wall_Trim_Window_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Trim_Window_03.fbx` |
| Office | `SM_Bld_Wall_Trim_Window_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Trim_Window_04.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Closed_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Closed_01.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Closed_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Closed_02.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Closed_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Closed_03.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Closed_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Closed_04.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Down_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Down_01.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Down_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Down_02.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Down_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Down_03.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Down_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Down_04.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Open_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Open_01.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Open_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Open_02.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Open_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Open_03.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Open_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Open_04.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Up_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Up_01.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Up_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Up_02.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Up_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Up_03.fbx` |
| Office | `SM_Bld_Wall_Window_Blinds_Up_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Wall_Window_Blinds_Up_04.fbx` |
| Office | `SM_Bld_WeatherCover_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_WeatherCover_01.fbx` |
| Office | `SM_Bld_Window_Awning_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Awning_01.fbx` |
| Office | `SM_Bld_Window_Awning_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Awning_Corner_01.fbx` |
| Office | `SM_Bld_Window_Awning_Corner_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Awning_Corner_02.fbx` |
| Office | `SM_Bld_Window_Awning_Half_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Awning_Half_01.fbx` |
| Office | `SM_Bld_Window_Awning_Large_Down_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Awning_Large_Down_01.fbx` |
| Office | `SM_Bld_Window_Awning_Large_Up_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Awning_Large_Up_01.fbx` |
| Office | `SM_Bld_Window_Awning_Slates_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Awning_Slates_01.fbx` |
| Office | `SM_Bld_Window_Cover_Glass_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Cover_Glass_01.fbx` |
| Office | `SM_Bld_Window_Cover_Glass_Gap_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Cover_Glass_Gap_01.fbx` |
| Office | `SM_Bld_Window_Cover_Pole_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Cover_Pole_01.fbx` |
| Office | `SM_Bld_Window_Net_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Net_01.fbx` |
| Office | `SM_Bld_Window_Net_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Net_Corner_01.fbx` |
| Office | `SM_Bld_Window_Net_Corner_Pole_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Net_Corner_Pole_01.fbx` |
| Office | `SM_Bld_Window_Net_Half_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Net_Half_01.fbx` |
| Office | `SM_Bld_Window_Net_Pole_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Window_Net_Pole_01.fbx` |
| Office | `SM_Chr_Attachment_Antlers_01` | Character attachments | `FBX/SM_Chr_Attachment_Antlers_01.fbx` |
| Office | `SM_Chr_Attachment_Headset_01` | Character attachments | `FBX/SM_Chr_Attachment_Headset_01.fbx` |
| Office | `SM_Chr_Attachment_Headset_02` | Character attachments | `FBX/SM_Chr_Attachment_Headset_02.fbx` |
| Office | `SM_Chr_Attachment_Identity_01` | Character attachments | `FBX/SM_Chr_Attachment_Identity_01.fbx` |
| Office | `SM_Chr_Attachment_Nametag_01` | Character attachments | `FBX/SM_Chr_Attachment_Nametag_01.fbx` |
| Office | `SM_Chr_Attachment_Pens_01` | Character attachments | `FBX/SM_Chr_Attachment_Pens_01.fbx` |
| Office | `SM_Prop_AirVent_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_AirVent_01.fbx` |
| Office | `SM_Prop_AirVent_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_AirVent_02.fbx` |
| Office | `SM_Prop_AirVent_Wall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_AirVent_Wall_01.fbx` |
| Office | `SM_Prop_Air_Horn_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Air_Horn_01.fbx` |
| Office | `SM_Prop_Aircon_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Aircon_01.fbx` |
| Office | `SM_Prop_Alcohol_Bottle_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Alcohol_Bottle_01.fbx` |
| Office | `SM_Prop_Alcohol_Glass_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Alcohol_Glass_01.fbx` |
| Office | `SM_Prop_ArcadeMachine_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ArcadeMachine_01.fbx` |
| Office | `SM_Prop_Balloon_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Balloon_01.fbx` |
| Office | `SM_Prop_Balloon_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Balloon_02.fbx` |
| Office | `SM_Prop_Bathroom_Light_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bathroom_Light_01.fbx` |
| Office | `SM_Prop_Bathroom_Mirror_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bathroom_Mirror_01.fbx` |
| Office | `SM_Prop_Bathroom_Sink_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bathroom_Sink_01.fbx` |
| Office | `SM_Prop_Bathroom_Sink_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bathroom_Sink_02.fbx` |
| Office | `SM_Prop_Benchseat_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Benchseat_01.fbx` |
| Office | `SM_Prop_BikeStand_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BikeStand_01.fbx` |
| Office | `SM_Prop_Bin_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bin_01.fbx` |
| Office | `SM_Prop_Bin_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bin_02.fbx` |
| Office | `SM_Prop_Bin_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bin_03.fbx` |
| Office | `SM_Prop_Bin_Rubbish_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bin_Rubbish_01.fbx` |
| Office | `SM_Prop_Blackboard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Blackboard_01.fbx` |
| Office | `SM_Prop_Blender_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Blender_01.fbx` |
| Office | `SM_Prop_Book_Group_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_01.fbx` |
| Office | `SM_Prop_Book_Group_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_02.fbx` |
| Office | `SM_Prop_Book_Group_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_03.fbx` |
| Office | `SM_Prop_Book_Group_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_04.fbx` |
| Office | `SM_Prop_Book_Group_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_05.fbx` |
| Office | `SM_Prop_Book_Group_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_06.fbx` |
| Office | `SM_Prop_Book_Group_07` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_07.fbx` |
| Office | `SM_Prop_Book_Group_08` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_08.fbx` |
| Office | `SM_Prop_Book_Magazine_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Magazine_01.fbx` |
| Office | `SM_Prop_Book_Magazine_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Magazine_02.fbx` |
| Office | `SM_Prop_Book_Phone_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Phone_01.fbx` |
| Office | `SM_Prop_Book_Phone_Open_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Phone_Open_01.fbx` |
| Office | `SM_Prop_Bottle_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bottle_01.fbx` |
| Office | `SM_Prop_Box_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Box_01.fbx` |
| Office | `SM_Prop_Briefcase_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Briefcase_01.fbx` |
| Office | `SM_Prop_Briefcase_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Briefcase_02.fbx` |
| Office | `SM_Prop_Briefcase_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Briefcase_03.fbx` |
| Office | `SM_Prop_Briefcase_Laptop_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Briefcase_Laptop_01.fbx` |
| Office | `SM_Prop_Broom_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Broom_01.fbx` |
| Office | `SM_Prop_Bucket_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bucket_01.fbx` |
| Office | `SM_Prop_Bucket_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bucket_02.fbx` |
| Office | `SM_Prop_Bunting_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bunting_01.fbx` |
| Office | `SM_Prop_Bunting_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bunting_02.fbx` |
| Office | `SM_Prop_Bunting_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bunting_03.fbx` |
| Office | `SM_Prop_CableTray_01_Cable_End_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_Cable_End_01.fbx` |
| Office | `SM_Prop_CableTray_01_Cable_End_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_Cable_End_02.fbx` |
| Office | `SM_Prop_CableTray_01_Cross` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_Cross.fbx` |
| Office | `SM_Prop_CableTray_01_Curve` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_Curve.fbx` |
| Office | `SM_Prop_CableTray_01_Curve_Reverse` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_Curve_Reverse.fbx` |
| Office | `SM_Prop_CableTray_01_Long` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_Long.fbx` |
| Office | `SM_Prop_CableTray_01_Short` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_Short.fbx` |
| Office | `SM_Prop_CableTray_01_ShortHalf` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_ShortHalf.fbx` |
| Office | `SM_Prop_CableTray_01_Tee` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CableTray_01_Tee.fbx` |
| Office | `SM_Prop_Cake_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cake_01.fbx` |
| Office | `SM_Prop_Calculator_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Calculator_01.fbx` |
| Office | `SM_Prop_Calculator_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Calculator_02.fbx` |
| Office | `SM_Prop_Calender_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Calender_01.fbx` |
| Office | `SM_Prop_Camera_Tripod_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Camera_Tripod_01.fbx` |
| Office | `SM_Prop_Camera_Tripod_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Camera_Tripod_02.fbx` |
| Office | `SM_Prop_Can_Soda_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Can_Soda_01.fbx` |
| Office | `SM_Prop_CardRoller_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CardRoller_01.fbx` |
| Office | `SM_Prop_Card_Reader_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Card_Reader_01.fbx` |
| Office | `SM_Prop_Card_Scanner_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Card_Scanner_01.fbx` |
| Office | `SM_Prop_Card_Scanner_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Card_Scanner_02.fbx` |
| Office | `SM_Prop_CardboardBox_Stack_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CardboardBox_Stack_01.fbx` |
| Office | `SM_Prop_Cart_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cart_01.fbx` |
| Office | `SM_Prop_Cart_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cart_02.fbx` |
| Office | `SM_Prop_Cd_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cd_01.fbx` |
| Office | `SM_Prop_CeilingFan_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingFan_01.fbx` |
| Office | `SM_Prop_CeilingFan_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingFan_02.fbx` |
| Office | `SM_Prop_Cellotape_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cellotape_01.fbx` |
| Office | `SM_Prop_Cellphone_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cellphone_01.fbx` |
| Office | `SM_Prop_Cellphone_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cellphone_02.fbx` |
| Office | `SM_Prop_Certificate_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Certificate_01.fbx` |
| Office | `SM_Prop_Chair_10` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Chair_10.fbx` |
| Office | `SM_Prop_Chair_11` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Chair_11.fbx` |
| Office | `SM_Prop_Chair_BeanBag_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Chair_BeanBag_01.fbx` |
| Office | `SM_Prop_Chair_BeanBag_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Chair_BeanBag_02.fbx` |
| Office | `SM_Prop_Chair_BeanBag_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Chair_BeanBag_03.fbx` |
| Office | `SM_Prop_Chair_BeanBag_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Chair_BeanBag_04.fbx` |
| Office | `SM_Prop_Child_Art_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Child_Art_01.fbx` |
| Office | `SM_Prop_ChoppingBoard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ChoppingBoard_01.fbx` |
| Office | `SM_Prop_ChoppingBoard_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ChoppingBoard_02.fbx` |
| Office | `SM_Prop_Clipboard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Clipboard_01.fbx` |
| Office | `SM_Prop_Clock_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Clock_01.fbx` |
| Office | `SM_Prop_Clock_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Clock_02.fbx` |
| Office | `SM_Prop_CoatRack_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoatRack_01.fbx` |
| Office | `SM_Prop_CoffeeMachine_Dripper_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoffeeMachine_Dripper_01.fbx` |
| Office | `SM_Prop_CoffeeMachine_Dripper_01_Pot_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoffeeMachine_Dripper_01_Pot_01.fbx` |
| Office | `SM_Prop_CoffeeMachine_Small_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoffeeMachine_Small_01.fbx` |
| Office | `SM_Prop_CoffeeTable_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoffeeTable_01.fbx` |
| Office | `SM_Prop_CoffeeTable_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoffeeTable_02.fbx` |
| Office | `SM_Prop_CoffeeTable_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoffeeTable_03.fbx` |
| Office | `SM_Prop_Coffee_Tray_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Coffee_Tray_01.fbx` |
| Office | `SM_Prop_Coffee_Tray_01_Full` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Coffee_Tray_01_Full.fbx` |
| Office | `SM_Prop_Concrete_Cube_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Concrete_Cube_01.fbx` |
| Office | `SM_Prop_Console_MegaCube_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Console_MegaCube_01.fbx` |
| Office | `SM_Prop_Console_PlayBox_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Console_PlayBox_01.fbx` |
| Office | `SM_Prop_Container_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Container_01.fbx` |
| Office | `SM_Prop_Controller_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Controller_01.fbx` |
| Office | `SM_Prop_Controller_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Controller_02.fbx` |
| Office | `SM_Prop_Cord_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cord_01.fbx` |
| Office | `SM_Prop_Cord_Board_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cord_Board_01.fbx` |
| Office | `SM_Prop_Cord_Desk_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cord_Desk_01.fbx` |
| Office | `SM_Prop_Cord_Desk_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cord_Desk_02.fbx` |
| Office | `SM_Prop_Cord_Pile_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cord_Pile_01.fbx` |
| Office | `SM_Prop_Cord_Wall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cord_Wall_01.fbx` |
| Office | `SM_Prop_CorkBoard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CorkBoard_01.fbx` |
| Office | `SM_Prop_CorkBoard_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CorkBoard_02.fbx` |
| Office | `SM_Prop_CorkBoard_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CorkBoard_03.fbx` |
| Office | `SM_Prop_CubicalWall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CubicalWall_01.fbx` |
| Office | `SM_Prop_CubicalWall_01_Half` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CubicalWall_01_Half.fbx` |
| Office | `SM_Prop_CubicalWall_Pillar_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CubicalWall_Pillar_01.fbx` |
| Office | `SM_Prop_CubicalWall_Pillar_Tall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CubicalWall_Pillar_Tall_01.fbx` |
| Office | `SM_Prop_CubicalWall_Tall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CubicalWall_Tall_01.fbx` |
| Office | `SM_Prop_CubicalWall_Tall_01_Half` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CubicalWall_Tall_01_Half.fbx` |
| Office | `SM_Prop_Cup_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_01.fbx` |
| Office | `SM_Prop_Cup_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_02.fbx` |
| Office | `SM_Prop_Cup_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_03.fbx` |
| Office | `SM_Prop_Cup_Boss_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Boss_01.fbx` |
| Office | `SM_Prop_Cup_Coffee_Disposable_Cap_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Coffee_Disposable_Cap_01.fbx` |
| Office | `SM_Prop_Cup_Coffee_Disposable_Closed_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Coffee_Disposable_Closed_01.fbx` |
| Office | `SM_Prop_Cup_Coffee_Disposable_Open_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Coffee_Disposable_Open_01.fbx` |
| Office | `SM_Prop_Cup_Coffee_Disposable_Open_Full_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Coffee_Disposable_Open_Full_01.fbx` |
| Office | `SM_Prop_Cup_Coffee_Disposable_Open_Mellow_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Coffee_Disposable_Open_Mellow_01.fbx` |
| Office | `SM_Prop_Cup_Lid_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Lid_01.fbx` |
| Office | `SM_Prop_Cup_Paper_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Paper_01.fbx` |
| Office | `SM_Prop_Cup_Pens_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Pens_01.fbx` |
| Office | `SM_Prop_Cup_Red_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Red_01.fbx` |
| Office | `SM_Prop_Cup_Saucer_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Saucer_03.fbx` |
| Office | `SM_Prop_Cup_Styrofoam_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cup_Styrofoam_01.fbx` |
| Office | `SM_Prop_Darkboard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Darkboard_01.fbx` |
| Office | `SM_Prop_DeskLamp_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DeskLamp_05.fbx` |
| Office | `SM_Prop_DeskLamp_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DeskLamp_06.fbx` |
| Office | `SM_Prop_DeskLamp_07` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DeskLamp_07.fbx` |
| Office | `SM_Prop_DeskLamp_08` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DeskLamp_08.fbx` |
| Office | `SM_Prop_DeskToy_NewtownsCradle_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DeskToy_NewtownsCradle_01.fbx` |
| Office | `SM_Prop_DeskToy_Orbiter_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DeskToy_Orbiter_01.fbx` |
| Office | `SM_Prop_Desklamp_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Desklamp_01.fbx` |
| Office | `SM_Prop_Desklamp_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Desklamp_02.fbx` |
| Office | `SM_Prop_Desklamp_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Desklamp_03.fbx` |
| Office | `SM_Prop_Desklamp_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Desklamp_04.fbx` |
| Office | `SM_Prop_Dishes_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Dishes_01.fbx` |
| Office | `SM_Prop_Dishes_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Dishes_02.fbx` |
| Office | `SM_Prop_Dishes_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Dishes_03.fbx` |
| Office | `SM_Prop_Dishes_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Dishes_04.fbx` |
| Office | `SM_Prop_Divider_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Divider_01.fbx` |
| Office | `SM_Prop_Divider_Folding_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Divider_Folding_01.fbx` |
| Office | `SM_Prop_Divider_Folding_01_Preset` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Divider_Folding_01_Preset.fbx` |
| Office | `SM_Prop_Divider_Half_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Divider_Half_01.fbx` |
| Office | `SM_Prop_Donut_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Donut_01.fbx` |
| Office | `SM_Prop_Donut_Box_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Donut_Box_01.fbx` |
| Office | `SM_Prop_Donut_Choc_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Donut_Choc_01.fbx` |
| Office | `SM_Prop_Donut_Cream_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Donut_Cream_01.fbx` |
| Office | `SM_Prop_Donut_Pink_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Donut_Pink_01.fbx` |
| Office | `SM_Prop_Donut_Pink_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Donut_Pink_02.fbx` |
| Office | `SM_Prop_Ducting_01_Cross` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Cross.fbx` |
| Office | `SM_Prop_Ducting_01_Curve` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Curve.fbx` |
| Office | `SM_Prop_Ducting_01_Curve_Cross` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Curve_Cross.fbx` |
| Office | `SM_Prop_Ducting_01_Curve_Tee` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Curve_Tee.fbx` |
| Office | `SM_Prop_Ducting_01_Curve_Tee_Reverse` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Curve_Tee_Reverse.fbx` |
| Office | `SM_Prop_Ducting_01_Long` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Long.fbx` |
| Office | `SM_Prop_Ducting_01_RightAngle` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_RightAngle.fbx` |
| Office | `SM_Prop_Ducting_01_RightAngle_Vent` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_RightAngle_Vent.fbx` |
| Office | `SM_Prop_Ducting_01_Short` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Short.fbx` |
| Office | `SM_Prop_Ducting_01_Short_T_Vent` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Short_T_Vent.fbx` |
| Office | `SM_Prop_Ducting_01_Short_Vent` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Short_Vent.fbx` |
| Office | `SM_Prop_Ducting_01_Tee` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_01_Tee.fbx` |
| Office | `SM_Prop_Ducting_02_Cap` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Cap.fbx` |
| Office | `SM_Prop_Ducting_02_Corner` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Corner.fbx` |
| Office | `SM_Prop_Ducting_02_Cross` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Cross.fbx` |
| Office | `SM_Prop_Ducting_02_Curve` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Curve.fbx` |
| Office | `SM_Prop_Ducting_02_Long` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Long.fbx` |
| Office | `SM_Prop_Ducting_02_RightAngle_Capped` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_RightAngle_Capped.fbx` |
| Office | `SM_Prop_Ducting_02_RightAngle_Large` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_RightAngle_Large.fbx` |
| Office | `SM_Prop_Ducting_02_RightAngle_Uncapped` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_RightAngle_Uncapped.fbx` |
| Office | `SM_Prop_Ducting_02_Short` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Short.fbx` |
| Office | `SM_Prop_Ducting_02_Short_Half` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Short_Half.fbx` |
| Office | `SM_Prop_Ducting_02_T` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_T.fbx` |
| Office | `SM_Prop_Ducting_02_Vent_Large` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Vent_Large.fbx` |
| Office | `SM_Prop_Ducting_02_Vent_Side` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Vent_Side.fbx` |
| Office | `SM_Prop_Ducting_02_Vent_Small` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ducting_02_Vent_Small.fbx` |
| Office | `SM_Prop_Dvd_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Dvd_01.fbx` |
| Office | `SM_Prop_Elevator_Button_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Elevator_Button_01.fbx` |
| Office | `SM_Prop_Elevator_Button_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Elevator_Button_02.fbx` |
| Office | `SM_Prop_Emergency_Axe_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Emergency_Axe_01.fbx` |
| Office | `SM_Prop_Employee_Wall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Employee_Wall_01.fbx` |
| Office | `SM_Prop_EnergyDrink_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_EnergyDrink_01.fbx` |
| Office | `SM_Prop_Eraser_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Eraser_01.fbx` |
| Office | `SM_Prop_Eraser_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Eraser_02.fbx` |
| Office | `SM_Prop_Eraser_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Eraser_03.fbx` |
| Office | `SM_Prop_Fan_Desk_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fan_Desk_01.fbx` |
| Office | `SM_Prop_Fan_Pedistal_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fan_Pedistal_01.fbx` |
| Office | `SM_Prop_Fan_USB_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fan_USB_01.fbx` |
| Office | `SM_Prop_FaxMachine_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FaxMachine_01.fbx` |
| Office | `SM_Prop_Figure_Cowgirl_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Figure_Cowgirl_01.fbx` |
| Office | `SM_Prop_Figure_Goblin_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Figure_Goblin_01.fbx` |
| Office | `SM_Prop_Figure_Knight_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Figure_Knight_01.fbx` |
| Office | `SM_Prop_Figure_Viking_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Figure_Viking_01.fbx` |
| Office | `SM_Prop_FireAlarm_Switch_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FireAlarm_Switch_01.fbx` |
| Office | `SM_Prop_Fire_Detector_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fire_Detector_01.fbx` |
| Office | `SM_Prop_Fire_Extinguisher_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fire_Extinguisher_01.fbx` |
| Office | `SM_Prop_Fish_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fish_01.fbx` |
| Office | `SM_Prop_Fishtank_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fishtank_01.fbx` |
| Office | `SM_Prop_Fishtank_FX_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fishtank_FX_01.fbx` |
| Office | `SM_Prop_Flash_Drive_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flash_Drive_01.fbx` |
| Office | `SM_Prop_Flash_Drive_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flash_Drive_02.fbx` |
| Office | `SM_Prop_FloppyDisk_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FloppyDisk_01.fbx` |
| Office | `SM_Prop_Flowers_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flowers_01.fbx` |
| Office | `SM_Prop_Flowers_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flowers_02.fbx` |
| Office | `SM_Prop_FolderTray_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FolderTray_01.fbx` |
| Office | `SM_Prop_FolderTray_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FolderTray_02.fbx` |
| Office | `SM_Prop_FolderTray_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FolderTray_03.fbx` |
| Office | `SM_Prop_FolderTray_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FolderTray_04.fbx` |
| Office | `SM_Prop_Folder_Holder_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_Holder_01.fbx` |
| Office | `SM_Prop_Folder_Holder_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_Holder_02.fbx` |
| Office | `SM_Prop_Folder_Holder_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_Holder_03.fbx` |
| Office | `SM_Prop_Folder_Holder_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_Holder_04.fbx` |
| Office | `SM_Prop_Folder_Manila_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_Manila_01.fbx` |
| Office | `SM_Prop_Folder_Manila_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_Manila_02.fbx` |
| Office | `SM_Prop_Folder_Manila_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_Manila_03.fbx` |
| Office | `SM_Prop_Folder_Manila_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_Manila_04.fbx` |
| Office | `SM_Prop_Folder_PVC_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_PVC_01.fbx` |
| Office | `SM_Prop_Folder_PVC_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Folder_PVC_02.fbx` |
| Office | `SM_Prop_FootRest_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FootRest_01.fbx` |
| Office | `SM_Prop_FruitBowl_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FruitBowl_01.fbx` |
| Office | `SM_Prop_Globe_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Globe_01.fbx` |
| Office | `SM_Prop_GraphicsTablet_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GraphicsTablet_01.fbx` |
| Office | `SM_Prop_GraphicsTablet_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GraphicsTablet_02.fbx` |
| Office | `SM_Prop_GraphicsTablet_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GraphicsTablet_03.fbx` |
| Office | `SM_Prop_GraphicsTablet_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GraphicsTablet_04.fbx` |
| Office | `SM_Prop_GraphicsTablet_StylusStand_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GraphicsTablet_StylusStand_01.fbx` |
| Office | `SM_Prop_GraphicsTablet_Stylus_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GraphicsTablet_Stylus_01.fbx` |
| Office | `SM_Prop_GreenScreen_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GreenScreen_01.fbx` |
| Office | `SM_Prop_GreenScreen_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GreenScreen_02.fbx` |
| Office | `SM_Prop_Guillotine_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Guillotine_01.fbx` |
| Office | `SM_Prop_Guillotine_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Guillotine_02.fbx` |
| Office | `SM_Prop_HDD_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HDD_01.fbx` |
| Office | `SM_Prop_HDD_Dock_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HDD_Dock_01.fbx` |
| Office | `SM_Prop_HDD_USB_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HDD_USB_01.fbx` |
| Office | `SM_Prop_HDD_USB_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HDD_USB_02.fbx` |
| Office | `SM_Prop_HDD_USB_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HDD_USB_03.fbx` |
| Office | `SM_Prop_HandDryer_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HandDryer_01.fbx` |
| Office | `SM_Prop_HandDryer_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HandDryer_02.fbx` |
| Office | `SM_Prop_Headphones_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Headphones_01.fbx` |
| Office | `SM_Prop_Headphones_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Headphones_02.fbx` |
| Office | `SM_Prop_Headset_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Headset_01.fbx` |
| Office | `SM_Prop_Headset_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Headset_02.fbx` |
| Office | `SM_Prop_HolePunch_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HolePunch_01.fbx` |
| Office | `SM_Prop_ID_Card_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ID_Card_01.fbx` |
| Office | `SM_Prop_Inhaler_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Inhaler_01.fbx` |
| Office | `SM_Prop_Janitor_Bucket_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Janitor_Bucket_01.fbx` |
| Office | `SM_Prop_Janitor_Cart_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Janitor_Cart_01.fbx` |
| Office | `SM_Prop_JellyStapler_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_JellyStapler_01.fbx` |
| Office | `SM_Prop_Jellybeans_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Jellybeans_01.fbx` |
| Office | `SM_Prop_Joystick_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Joystick_01.fbx` |
| Office | `SM_Prop_Joystick_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Joystick_02.fbx` |
| Office | `SM_Prop_Jukebox_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Jukebox_01.fbx` |
| Office | `SM_Prop_Keypad_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Keypad_01.fbx` |
| Office | `SM_Prop_Kitchen_CounterSink_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_CounterSink_01.fbx` |
| Office | `SM_Prop_Kitchen_CounterSink_Dishes_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_CounterSink_Dishes_01.fbx` |
| Office | `SM_Prop_Kitchen_Counter_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_Counter_01.fbx` |
| Office | `SM_Prop_Knife_Holder_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Knife_Holder_01.fbx` |
| Office | `SM_Prop_Knife_Holder_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Knife_Holder_02.fbx` |
| Office | `SM_Prop_LaptopStand_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_LaptopStand_01.fbx` |
| Office | `SM_Prop_LaptopStand_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_LaptopStand_02.fbx` |
| Office | `SM_Prop_Laptop_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Laptop_01.fbx` |
| Office | `SM_Prop_Laptop_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Laptop_02.fbx` |
| Office | `SM_Prop_Laptop_Folding_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Laptop_Folding_01.fbx` |
| Office | `SM_Prop_Laptop_Folding_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Laptop_Folding_02.fbx` |
| Office | `SM_Prop_Light_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_01.fbx` |
| Office | `SM_Prop_Light_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_02.fbx` |
| Office | `SM_Prop_Light_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_03.fbx` |
| Office | `SM_Prop_Light_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_04.fbx` |
| Office | `SM_Prop_Light_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_05.fbx` |
| Office | `SM_Prop_Light_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_06.fbx` |
| Office | `SM_Prop_Light_07` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_07.fbx` |
| Office | `SM_Prop_Light_08` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_08.fbx` |
| Office | `SM_Prop_Light_Fluorescent_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Light_Fluorescent_01.fbx` |
| Office | `SM_Prop_Lunchbox_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Lunchbox_01.fbx` |
| Office | `SM_Prop_Lunchbox_Plastic_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Lunchbox_Plastic_01.fbx` |
| Office | `SM_Prop_Microphone_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Microphone_01.fbx` |
| Office | `SM_Prop_Microphone_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Microphone_02.fbx` |
| Office | `SM_Prop_Microphone_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Microphone_03.fbx` |
| Office | `SM_Prop_Milk_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Milk_01.fbx` |
| Office | `SM_Prop_Milk_Claimed_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Milk_Claimed_01.fbx` |
| Office | `SM_Prop_MiniFridge_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_MiniFridge_01.fbx` |
| Office | `SM_Prop_Minigolf_Ball_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Minigolf_Ball_01.fbx` |
| Office | `SM_Prop_Minigolf_Club_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Minigolf_Club_01.fbx` |
| Office | `SM_Prop_Minigolf_Flag_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Minigolf_Flag_01.fbx` |
| Office | `SM_Prop_Minigolf_Green_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Minigolf_Green_01.fbx` |
| Office | `SM_Prop_Mints_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Mints_01.fbx` |
| Office | `SM_Prop_Modem_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Modem_01.fbx` |
| Office | `SM_Prop_Modem_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Modem_02.fbx` |
| Office | `SM_Prop_Modem_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Modem_03.fbx` |
| Office | `SM_Prop_Modem_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Modem_04.fbx` |
| Office | `SM_Prop_Mop_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Mop_01.fbx` |
| Office | `SM_Prop_Mop_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Mop_02.fbx` |
| Office | `SM_Prop_NamePlate_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_NamePlate_01.fbx` |
| Office | `SM_Prop_Napkins_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Napkins_01.fbx` |
| Office | `SM_Prop_Napkins_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Napkins_02.fbx` |
| Office | `SM_Prop_Neon_Cactus_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Neon_Cactus_01.fbx` |
| Office | `SM_Prop_NetCable_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_NetCable_01.fbx` |
| Office | `SM_Prop_NetCable_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_NetCable_02.fbx` |
| Office | `SM_Prop_NetCable_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_NetCable_03.fbx` |
| Office | `SM_Prop_NotePad_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_NotePad_01.fbx` |
| Office | `SM_Prop_NotePad_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_NotePad_02.fbx` |
| Office | `SM_Prop_Note_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Note_01.fbx` |
| Office | `SM_Prop_Note_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Note_02.fbx` |
| Office | `SM_Prop_Note_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Note_03.fbx` |
| Office | `SM_Prop_Note_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Note_04.fbx` |
| Office | `SM_Prop_Note_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Note_05.fbx` |
| Office | `SM_Prop_Note_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Note_06.fbx` |
| Office | `SM_Prop_Note_07` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Note_07.fbx` |
| Office | `SM_Prop_OHP_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_OHP_01.fbx` |
| Office | `SM_Prop_Outdoor_Seat_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Outdoor_Seat_01.fbx` |
| Office | `SM_Prop_Pallet_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pallet_01.fbx` |
| Office | `SM_Prop_Pan_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pan_01.fbx` |
| Office | `SM_Prop_PaperRoll_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PaperRoll_01.fbx` |
| Office | `SM_Prop_PaperShredder_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PaperShredder_01.fbx` |
| Office | `SM_Prop_PaperTowel_Dispenser_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PaperTowel_Dispenser_01.fbx` |
| Office | `SM_Prop_PaperTray_01_Empty_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PaperTray_01_Empty_01.fbx` |
| Office | `SM_Prop_PaperTray_01_Full_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PaperTray_01_Full_01.fbx` |
| Office | `SM_Prop_Paper_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_01.fbx` |
| Office | `SM_Prop_Paper_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_02.fbx` |
| Office | `SM_Prop_Paper_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_03.fbx` |
| Office | `SM_Prop_Paper_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_04.fbx` |
| Office | `SM_Prop_Paper_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_05.fbx` |
| Office | `SM_Prop_Paper_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_06.fbx` |
| Office | `SM_Prop_Paper_Lewd_Copy_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_Lewd_Copy_01.fbx` |
| Office | `SM_Prop_Paper_Lewd_Copy_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_Lewd_Copy_02.fbx` |
| Office | `SM_Prop_Paper_Pile_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_Pile_01.fbx` |
| Office | `SM_Prop_Paper_Pile_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_Pile_02.fbx` |
| Office | `SM_Prop_Paper_Pile_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_Pile_03.fbx` |
| Office | `SM_Prop_Paper_Plane_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Paper_Plane_01.fbx` |
| Office | `SM_Prop_Papers_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Papers_01.fbx` |
| Office | `SM_Prop_Papers_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Papers_02.fbx` |
| Office | `SM_Prop_Papers_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Papers_03.fbx` |
| Office | `SM_Prop_Party_Hat_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Party_Hat_01.fbx` |
| Office | `SM_Prop_Party_Hat_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Party_Hat_02.fbx` |
| Office | `SM_Prop_Party_Hat_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Party_Hat_03.fbx` |
| Office | `SM_Prop_Pen_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pen_01.fbx` |
| Office | `SM_Prop_Pen_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pen_02.fbx` |
| Office | `SM_Prop_Pen_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pen_03.fbx` |
| Office | `SM_Prop_Pen_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pen_04.fbx` |
| Office | `SM_Prop_Pen_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pen_05.fbx` |
| Office | `SM_Prop_Pen_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pen_06.fbx` |
| Office | `SM_Prop_PencilCup_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PencilCup_01.fbx` |
| Office | `SM_Prop_Pencil_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pencil_01.fbx` |
| Office | `SM_Prop_Pencil_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pencil_02.fbx` |
| Office | `SM_Prop_Pencil_Sharpener_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pencil_Sharpener_01.fbx` |
| Office | `SM_Prop_Pencil_Sharpener_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pencil_Sharpener_02.fbx` |
| Office | `SM_Prop_Phone_Conference_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Phone_Conference_01.fbx` |
| Office | `SM_Prop_Phone_Desk_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Phone_Desk_01.fbx` |
| Office | `SM_Prop_Phone_Portable_01_Base_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Phone_Portable_01_Base_01.fbx` |
| Office | `SM_Prop_Phone_Portable_01_Handset_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Phone_Portable_01_Handset_01.fbx` |
| Office | `SM_Prop_Phone_Rotary_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Phone_Rotary_01.fbx` |
| Office | `SM_Prop_Photo_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Photo_01.fbx` |
| Office | `SM_Prop_Photo_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Photo_02.fbx` |
| Office | `SM_Prop_Photo_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Photo_03.fbx` |
| Office | `SM_Prop_Photo_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Photo_04.fbx` |
| Office | `SM_Prop_Photo_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Photo_05.fbx` |
| Office | `SM_Prop_Photo_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Photo_06.fbx` |
| Office | `SM_Prop_Photocopier_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Photocopier_01.fbx` |
| Office | `SM_Prop_Photocopier_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Photocopier_02.fbx` |
| Office | `SM_Prop_Pills_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pills_01.fbx` |
| Office | `SM_Prop_Pills_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pills_02.fbx` |
| Office | `SM_Prop_Pipe_01_Cap` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pipe_01_Cap.fbx` |
| Office | `SM_Prop_Pipe_01_Cross` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pipe_01_Cross.fbx` |
| Office | `SM_Prop_Pipe_01_Curve` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pipe_01_Curve.fbx` |
| Office | `SM_Prop_Pipe_01_Long` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pipe_01_Long.fbx` |
| Office | `SM_Prop_Pipe_01_RightAngle` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pipe_01_RightAngle.fbx` |
| Office | `SM_Prop_Pipe_01_Short` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pipe_01_Short.fbx` |
| Office | `SM_Prop_Pipe_01_Tee` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pipe_01_Tee.fbx` |
| Office | `SM_Prop_Pole_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pole_01.fbx` |
| Office | `SM_Prop_PoolBall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PoolBall_01.fbx` |
| Office | `SM_Prop_PoolBall_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PoolBall_02.fbx` |
| Office | `SM_Prop_PoolBall_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PoolBall_03.fbx` |
| Office | `SM_Prop_PoolBall_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PoolBall_04.fbx` |
| Office | `SM_Prop_PoolCue_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PoolCue_01.fbx` |
| Office | `SM_Prop_PoolTable_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PoolTable_01.fbx` |
| Office | `SM_Prop_PoolTable_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PoolTable_02.fbx` |
| Office | `SM_Prop_PoolTriangle_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PoolTriangle_01.fbx` |
| Office | `SM_Prop_Poster_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Poster_01.fbx` |
| Office | `SM_Prop_Poster_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Poster_02.fbx` |
| Office | `SM_Prop_Poster_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Poster_03.fbx` |
| Office | `SM_Prop_Poster_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Poster_04.fbx` |
| Office | `SM_Prop_Poster_Stocks_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Poster_Stocks_01.fbx` |
| Office | `SM_Prop_Pot_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_01.fbx` |
| Office | `SM_Prop_Pot_Spilled_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_Spilled_01.fbx` |
| Office | `SM_Prop_PowerBox_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PowerBox_02.fbx` |
| Office | `SM_Prop_Powerbox_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Powerbox_01.fbx` |
| Office | `SM_Prop_Prank_Cushion_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Prank_Cushion_01.fbx` |
| Office | `SM_Prop_Presentation_Chart_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Presentation_Chart_01.fbx` |
| Office | `SM_Prop_Printer_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Printer_01.fbx` |
| Office | `SM_Prop_Printer_3D_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Printer_3D_01.fbx` |
| Office | `SM_Prop_Printer_3D_Toy_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Printer_3D_Toy_01.fbx` |
| Office | `SM_Prop_Printer_Mini_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Printer_Mini_01.fbx` |
| Office | `SM_Prop_ProjectorScreen_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ProjectorScreen_01.fbx` |
| Office | `SM_Prop_ProjectorScreen_02_Down` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ProjectorScreen_02_Down.fbx` |
| Office | `SM_Prop_ProjectorScreen_02_Up` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ProjectorScreen_02_Up.fbx` |
| Office | `SM_Prop_Projector_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Projector_01.fbx` |
| Office | `SM_Prop_Projector_01_Angled` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Projector_01_Angled.fbx` |
| Office | `SM_Prop_Projector_01_Ceiling` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Projector_01_Ceiling.fbx` |
| Office | `SM_Prop_Projector_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Projector_02.fbx` |
| Office | `SM_Prop_Propane_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Propane_01.fbx` |
| Office | `SM_Prop_PuzzleCube_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PuzzleCube_01.fbx` |
| Office | `SM_Prop_Radio_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Radio_01.fbx` |
| Office | `SM_Prop_Radio_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Radio_02.fbx` |
| Office | `SM_Prop_Rolling_TV_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rolling_TV_01.fbx` |
| Office | `SM_Prop_Rug_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rug_01.fbx` |
| Office | `SM_Prop_Rug_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rug_02.fbx` |
| Office | `SM_Prop_Rug_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rug_03.fbx` |
| Office | `SM_Prop_Rug_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rug_04.fbx` |
| Office | `SM_Prop_Rug_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rug_05.fbx` |
| Office | `SM_Prop_Ruler_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ruler_01.fbx` |
| Office | `SM_Prop_SD_Card_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SD_Card_01.fbx` |
| Office | `SM_Prop_Sandwich_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sandwich_01.fbx` |
| Office | `SM_Prop_Sandwich_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sandwich_02.fbx` |
| Office | `SM_Prop_Scissors_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Scissors_01.fbx` |
| Office | `SM_Prop_Scissors_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Scissors_02.fbx` |
| Office | `SM_Prop_Sculpture_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sculpture_01.fbx` |
| Office | `SM_Prop_Sculpture_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sculpture_02.fbx` |
| Office | `SM_Prop_Sculpture_Base_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sculpture_Base_01.fbx` |
| Office | `SM_Prop_Security_Camera_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Security_Camera_01.fbx` |
| Office | `SM_Prop_Security_Camera_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Security_Camera_02.fbx` |
| Office | `SM_Prop_Server_Cabinet_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Cabinet_01.fbx` |
| Office | `SM_Prop_Server_Cabinet_01_Full` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Cabinet_01_Full.fbx` |
| Office | `SM_Prop_Server_Cabinet_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Cabinet_02.fbx` |
| Office | `SM_Prop_Server_Cabinet_02_Full` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Cabinet_02_Full.fbx` |
| Office | `SM_Prop_Server_Cabinet_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Cabinet_03.fbx` |
| Office | `SM_Prop_Server_Cabinet_03_Full` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Cabinet_03_Full.fbx` |
| Office | `SM_Prop_Server_Node_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Node_01.fbx` |
| Office | `SM_Prop_Server_Node_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Node_02.fbx` |
| Office | `SM_Prop_Server_Node_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Server_Node_03.fbx` |
| Office | `SM_Prop_Shelf_Wall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Shelf_Wall_01.fbx` |
| Office | `SM_Prop_Shelf_Wall_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Shelf_Wall_02.fbx` |
| Office | `SM_Prop_Shelf_Wall_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Shelf_Wall_03.fbx` |
| Office | `SM_Prop_Sign_Director_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Director_01.fbx` |
| Office | `SM_Prop_Sign_Exit_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Exit_01.fbx` |
| Office | `SM_Prop_Sign_HR_Dep_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_HR_Dep_01.fbx` |
| Office | `SM_Prop_Sign_Kitchen_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Kitchen_01.fbx` |
| Office | `SM_Prop_Sign_Manager_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Manager_01.fbx` |
| Office | `SM_Prop_Sign_OutofOrder_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_OutofOrder_01.fbx` |
| Office | `SM_Prop_Sign_Receptionist_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Receptionist_01.fbx` |
| Office | `SM_Prop_Sign_Sales_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Sales_01.fbx` |
| Office | `SM_Prop_Sign_Stairs_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Stairs_01.fbx` |
| Office | `SM_Prop_Sign_Toilets_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Toilets_01.fbx` |
| Office | `SM_Prop_Sign_Toilets_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Toilets_02.fbx` |
| Office | `SM_Prop_Sign_Toilets_Disabled_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Toilets_Disabled_01.fbx` |
| Office | `SM_Prop_Sign_Toilets_Female_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Toilets_Female_01.fbx` |
| Office | `SM_Prop_Sign_Toilets_Male_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Toilets_Male_01.fbx` |
| Office | `SM_Prop_Sign_Wetfloor_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Wetfloor_01.fbx` |
| Office | `SM_Prop_Sink_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sink_01.fbx` |
| Office | `SM_Prop_Small_Hedge_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Small_Hedge_01.fbx` |
| Office | `SM_Prop_Snack_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_01.fbx` |
| Office | `SM_Prop_Snack_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_02.fbx` |
| Office | `SM_Prop_Snack_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_03.fbx` |
| Office | `SM_Prop_Snack_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_04.fbx` |
| Office | `SM_Prop_Snack_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_05.fbx` |
| Office | `SM_Prop_Snack_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_06.fbx` |
| Office | `SM_Prop_Snack_07` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_07.fbx` |
| Office | `SM_Prop_Snack_08` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_08.fbx` |
| Office | `SM_Prop_Snack_09` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_09.fbx` |
| Office | `SM_Prop_Snack_10` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_10.fbx` |
| Office | `SM_Prop_Snack_11` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_11.fbx` |
| Office | `SM_Prop_Snack_12` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_12.fbx` |
| Office | `SM_Prop_Snack_13` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_13.fbx` |
| Office | `SM_Prop_Snack_14` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_14.fbx` |
| Office | `SM_Prop_Snack_15` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_15.fbx` |
| Office | `SM_Prop_Snack_16` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_16.fbx` |
| Office | `SM_Prop_Snack_17` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_17.fbx` |
| Office | `SM_Prop_Snack_18` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Snack_18.fbx` |
| Office | `SM_Prop_Soap_Dispenser_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Soap_Dispenser_01.fbx` |
| Office | `SM_Prop_Socket_Floor_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Socket_Floor_01.fbx` |
| Office | `SM_Prop_Socket_Switch_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Socket_Switch_01.fbx` |
| Office | `SM_Prop_Socket_Wall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Socket_Wall_01.fbx` |
| Office | `SM_Prop_Socket_Wall_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Socket_Wall_02.fbx` |
| Office | `SM_Prop_Spaceship_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Spaceship_01.fbx` |
| Office | `SM_Prop_Speaker_Bluetooth_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Speaker_Bluetooth_01.fbx` |
| Office | `SM_Prop_Speaker_Bluetooth_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Speaker_Bluetooth_02.fbx` |
| Office | `SM_Prop_Speaker_Computer_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Speaker_Computer_01.fbx` |
| Office | `SM_Prop_Spouting_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Spouting_01.fbx` |
| Office | `SM_Prop_Spouting_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Spouting_02.fbx` |
| Office | `SM_Prop_Spouting_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Spouting_03.fbx` |
| Office | `SM_Prop_Spouting_Top_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Spouting_Top_01.fbx` |
| Office | `SM_Prop_SprayBottle_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SprayBottle_01.fbx` |
| Office | `SM_Prop_Sprinkler` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sprinkler.fbx` |
| Office | `SM_Prop_Stapler_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Stapler_01.fbx` |
| Office | `SM_Prop_Streamer_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Streamer_01.fbx` |
| Office | `SM_Prop_Streamer_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Streamer_02.fbx` |
| Office | `SM_Prop_SwissBall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SwissBall_01.fbx` |
| Office | `SM_Prop_TableFootball_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_TableFootball_01.fbx` |
| Office | `SM_Prop_TableFootball_Ball_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_TableFootball_Ball_01.fbx` |
| Office | `SM_Prop_TableTennis_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_TableTennis_01.fbx` |
| Office | `SM_Prop_TableTennis_Ball_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_TableTennis_Ball_01.fbx` |
| Office | `SM_Prop_TableTennis_Paddle_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_TableTennis_Paddle_01.fbx` |
| Office | `SM_Prop_Table_Conference_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Table_Conference_01.fbx` |
| Office | `SM_Prop_Table_Conference_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Table_Conference_02.fbx` |
| Office | `SM_Prop_Table_Conference_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Table_Conference_03.fbx` |
| Office | `SM_Prop_Table_Drafting_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Table_Drafting_01.fbx` |
| Office | `SM_Prop_Table_Round_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Table_Round_01.fbx` |
| Office | `SM_Prop_Table_Round_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Table_Round_02.fbx` |
| Office | `SM_Prop_Toast_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toast_01.fbx` |
| Office | `SM_Prop_Toast_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toast_02.fbx` |
| Office | `SM_Prop_Toast_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toast_03.fbx` |
| Office | `SM_Prop_Toaster_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toaster_01.fbx` |
| Office | `SM_Prop_Toaster_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toaster_02.fbx` |
| Office | `SM_Prop_ToiletStalls_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToiletStalls_01.fbx` |
| Office | `SM_Prop_Toilet_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toilet_01.fbx` |
| Office | `SM_Prop_Toilet_Paper_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toilet_Paper_01.fbx` |
| Office | `SM_Prop_Toilet_Paper_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toilet_Paper_02.fbx` |
| Office | `SM_Prop_Trashbin_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Trashbin_01.fbx` |
| Office | `SM_Prop_Tree_Round_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Tree_Round_01.fbx` |
| Office | `SM_Prop_Trophy_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Trophy_01.fbx` |
| Office | `SM_Prop_Typewriter_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Typewriter_01.fbx` |
| Office | `SM_Prop_Urinal_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Urinal_01.fbx` |
| Office | `SM_Prop_Urinal_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Urinal_02.fbx` |
| Office | `SM_Prop_VCR_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_VCR_01.fbx` |
| Office | `SM_Prop_VHS_Tape_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_VHS_Tape_01.fbx` |
| Office | `SM_Prop_Vacuum_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Vacuum_01.fbx` |
| Office | `SM_Prop_VendingMachine_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_VendingMachine_01.fbx` |
| Office | `SM_Prop_WallDressing_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WallDressing_01.fbx` |
| Office | `SM_Prop_WallDressing_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WallDressing_02.fbx` |
| Office | `SM_Prop_WallDressing_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WallDressing_03.fbx` |
| Office | `SM_Prop_WallDressing_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WallDressing_04.fbx` |
| Office | `SM_Prop_WallDressing_Clean_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WallDressing_Clean_01.fbx` |
| Office | `SM_Prop_Wall_Electronics_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Wall_Electronics_01.fbx` |
| Office | `SM_Prop_WaterCooler_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WaterCooler_01.fbx` |
| Office | `SM_Prop_Webcam_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Webcam_01.fbx` |
| Office | `SM_Prop_Webcam_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Webcam_02.fbx` |
| Office | `SM_Prop_Whiteboard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Whiteboard_01.fbx` |
| Office | `SM_Prop_Whiteboard_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Whiteboard_02.fbx` |
| Office | `SM_Prop_Xmas_Present_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Xmas_Present_01.fbx` |
| Office | `SM_Prop_Xmas_Present_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Xmas_Present_02.fbx` |
| Office | `SM_Prop_Xmas_Present_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Xmas_Present_03.fbx` |
| Office | `SM_Prop_Xmas_Present_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Xmas_Present_04.fbx` |
| Office | `SM_Prop_Xmas_Present_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Xmas_Present_05.fbx` |
| Office | `SM_Prop_Xmas_Tree_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Xmas_Tree_01.fbx` |
| Office | `SM_Prop_Xmas_Tree_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Xmas_Tree_02.fbx` |
| Office | `SM_Prop_Xmas_Tree_Base_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Xmas_Tree_Base_01.fbx` |
| Office | `SM_Wep_ToyGun_OneShot_01` | No part yet | `FBX/SM_Wep_ToyGun_OneShot_01.fbx` |
| Office | `SM_Wep_ToyGun_Rifle_01` | No part yet | `FBX/SM_Wep_ToyGun_Rifle_01.fbx` |
| Office | `SM_Wep_ToyGun_SMG_01` | No part yet | `FBX/SM_Wep_ToyGun_SMG_01.fbx` |
| Office | `SM_Wep_ToyGun_Shotgun_01` | No part yet | `FBX/SM_Wep_ToyGun_Shotgun_01.fbx` |
| Town | `SK_Character_Daughter_01` | No part yet | `Characters/SK_Character_Daughter_01.fbx` |
| Town | `SK_Character_Father_01` | No part yet | `Characters/SK_Character_Father_01.fbx` |
| Town | `SK_Character_Father_02` | No part yet | `Characters/SK_Character_Father_02.fbx` |
| Town | `SK_Character_Mother_01` | No part yet | `Characters/SK_Character_Mother_01.fbx` |
| Town | `SK_Character_Mother_02` | No part yet | `Characters/SK_Character_Mother_02.fbx` |
| Town | `SK_Character_SchoolBoy_01` | No part yet | `Characters/SK_Character_SchoolBoy_01.fbx` |
| Town | `SK_Character_SchoolGirl_01` | No part yet | `Characters/SK_Character_SchoolGirl_01.fbx` |
| Town | `SK_Character_ShopKeeper_01` | No part yet | `Characters/SK_Character_ShopKeeper_01.fbx` |
| Town | `SK_Character_Son_01` | No part yet | `Characters/SK_Character_Son_01.fbx` |
| Town | `SM_Bld_Chimney_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Chimney_01.fbx` |
| Town | `SM_Bld_Chimney_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Chimney_02.fbx` |
| Town | `SM_Bld_Church_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Church_01.fbx` |
| Town | `SM_Bld_GardenShed_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_GardenShed_01.fbx` |
| Town | `SM_Bld_House_Concrete_Steps_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Concrete_Steps_01.fbx` |
| Town | `SM_Bld_House_DeckRail_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_DeckRail_01.fbx` |
| Town | `SM_Bld_House_DeckSteps_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_DeckSteps_01.fbx` |
| Town | `SM_Bld_House_Deck_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_01.fbx` |
| Town | `SM_Bld_House_Deck_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_02.fbx` |
| Town | `SM_Bld_House_Deck_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_03.fbx` |
| Town | `SM_Bld_House_Deck_05` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_05.fbx` |
| Town | `SM_Bld_House_Deck_End_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_End_01.fbx` |
| Town | `SM_Bld_House_Deck_Post_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Post_01.fbx` |
| Town | `SM_Bld_House_Deck_Rail_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Rail_01.fbx` |
| Town | `SM_Bld_House_Deck_Rail_End_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Rail_End_01.fbx` |
| Town | `SM_Bld_House_Deck_Roof_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Roof_01.fbx` |
| Town | `SM_Bld_House_Deck_Roof_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Roof_02.fbx` |
| Town | `SM_Bld_House_Deck_Roof_02Shape` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Roof_02Shape.fbx` |
| Town | `SM_Bld_House_Deck_Roof_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Roof_03.fbx` |
| Town | `SM_Bld_House_Deck_Roof_End_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Roof_End_01.fbx` |
| Town | `SM_Bld_House_Deck_Roof_InnerCorner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Roof_InnerCorner_01.fbx` |
| Town | `SM_Bld_House_Deck_Roof_InnerCorner_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Roof_InnerCorner_02.fbx` |
| Town | `SM_Bld_House_Deck_Roof_InnerCorner_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Deck_Roof_InnerCorner_03.fbx` |
| Town | `SM_Bld_House_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Door_01.fbx` |
| Town | `SM_Bld_House_Door_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Door_02.fbx` |
| Town | `SM_Bld_House_Door_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Door_03.fbx` |
| Town | `SM_Bld_House_DrainPipe_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_DrainPipe_01.fbx` |
| Town | `SM_Bld_House_DrainPipe_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_DrainPipe_02.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GarageDoor_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GarageDoor_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GarageDoor_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GarageDoor_02.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_02.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_03.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Corner_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Door_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Door_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Door_02.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Door_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Door_03.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Garage_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Garage_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Garage_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Garage_Window_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Window_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Window_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Window_02.fbx` |
| Town | `SM_Bld_House_ExteriorWall_GroundFloor_Window_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_GroundFloor_Window_03.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_02.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_03.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_04.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_Corner_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_Corner_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_Corner_02.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_Corner_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_Corner_04.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_Window_01.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_Window_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_Window_02.fbx` |
| Town | `SM_Bld_House_ExteriorWall_UpperFloor_Window_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_ExteriorWall_UpperFloor_Window_03.fbx` |
| Town | `SM_Bld_House_Garage_Floor_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Garage_Floor_01.fbx` |
| Town | `SM_Bld_House_InteriorWall_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InteriorWall_01.fbx` |
| Town | `SM_Bld_House_InteriorWall_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InteriorWall_02.fbx` |
| Town | `SM_Bld_House_InteriorWall_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InteriorWall_03.fbx` |
| Town | `SM_Bld_House_InteriorWall_Cap_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InteriorWall_Cap_01.fbx` |
| Town | `SM_Bld_House_InteriorWall_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InteriorWall_Corner_01.fbx` |
| Town | `SM_Bld_House_InteriorWall_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InteriorWall_Door_01.fbx` |
| Town | `SM_Bld_House_InteriorWall_UpperFloorFiller_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InteriorWall_UpperFloorFiller_01.fbx` |
| Town | `SM_Bld_House_Interior_Ceiling_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Ceiling_01.fbx` |
| Town | `SM_Bld_House_Interior_Floor_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Floor_01.fbx` |
| Town | `SM_Bld_House_Interior_GarageCeiling_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_GarageCeiling_01.fbx` |
| Town | `SM_Bld_House_Interior_Rail_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Rail_01.fbx` |
| Town | `SM_Bld_House_Interior_Rail_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Rail_02.fbx` |
| Town | `SM_Bld_House_Interior_Rail_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Rail_03.fbx` |
| Town | `SM_Bld_House_Interior_Rail_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Rail_04.fbx` |
| Town | `SM_Bld_House_Interior_StairsRail_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsRail_02.fbx` |
| Town | `SM_Bld_House_Interior_StairsRail_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsRail_03.fbx` |
| Town | `SM_Bld_House_Interior_StairsRail_Left_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsRail_Left_01.fbx` |
| Town | `SM_Bld_House_Interior_StairsRail_Post_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsRail_Post_01.fbx` |
| Town | `SM_Bld_House_Interior_StairsRail_Right_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsRail_Right_01.fbx` |
| Town | `SM_Bld_House_Interior_StairsRail_Right_01_Alt` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsRail_Right_01_Alt.fbx` |
| Town | `SM_Bld_House_Interior_StairsSide_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsSide_02.fbx` |
| Town | `SM_Bld_House_Interior_StairsSide_Left_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsSide_Left_01.fbx` |
| Town | `SM_Bld_House_Interior_StairsSide_Right_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsSide_Right_01.fbx` |
| Town | `SM_Bld_House_Interior_StairsWall_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsWall_02.fbx` |
| Town | `SM_Bld_House_Interior_StairsWall_Left_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsWall_Left_01.fbx` |
| Town | `SM_Bld_House_Interior_StairsWall_Right_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_StairsWall_Right_01.fbx` |
| Town | `SM_Bld_House_Interior_Stairs_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Stairs_01.fbx` |
| Town | `SM_Bld_House_Interior_Stairs_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Stairs_02.fbx` |
| Town | `SM_Bld_House_Interior_Stairs_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Stairs_03.fbx` |
| Town | `SM_Bld_House_Interior_Stairs_Ceiling_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Stairs_Ceiling_01.fbx` |
| Town | `SM_Bld_House_Interior_Stairs_WallGap_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Stairs_WallGap_01.fbx` |
| Town | `SM_Bld_House_Interior_Stairs_WallGap_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Interior_Stairs_WallGap_02.fbx` |
| Town | `SM_Bld_House_InternalWall_Garage_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InternalWall_Garage_01.fbx` |
| Town | `SM_Bld_House_InternalWall_Garage_Door_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InternalWall_Garage_Door_01.fbx` |
| Town | `SM_Bld_House_InternalWall_SingleGap_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_InternalWall_SingleGap_01.fbx` |
| Town | `SM_Bld_House_Preset_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_01.fbx` |
| Town | `SM_Bld_House_Preset_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_02.fbx` |
| Town | `SM_Bld_House_Preset_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_03.fbx` |
| Town | `SM_Bld_House_Preset_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_04.fbx` |
| Town | `SM_Bld_House_Preset_05` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_05.fbx` |
| Town | `SM_Bld_House_Preset_06` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_06.fbx` |
| Town | `SM_Bld_House_Preset_07` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_07.fbx` |
| Town | `SM_Bld_House_Preset_08` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_08.fbx` |
| Town | `SM_Bld_House_Preset_09` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_09.fbx` |
| Town | `SM_Bld_House_Preset_10` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_10.fbx` |
| Town | `SM_Bld_House_Preset_11` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_11.fbx` |
| Town | `SM_Bld_House_Preset_Garage_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Preset_Garage_01.fbx` |
| Town | `SM_Bld_House_RanchSlider_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_RanchSlider_01.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Cap_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Cap_01.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Cap_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Cap_02.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Cap_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Cap_Corner_01.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Cap_Corner_Short_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Cap_Corner_Short_01.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Cap_Short_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Cap_Short_01.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Cap_Short_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Cap_Short_02.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Corner_01.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Corner_Middle_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Corner_Middle_02.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Gutter_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Gutter_01.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Gutter_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Gutter_02.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Gutter_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Gutter_03.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Gutter_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Gutter_04.fbx` |
| Town | `SM_Bld_House_Roof_Angled_Middle_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Angled_Middle_01.fbx` |
| Town | `SM_Bld_House_Roof_EndCap_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_EndCap_01.fbx` |
| Town | `SM_Bld_House_Roof_EndCap_TopLong_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_EndCap_TopLong_01.fbx` |
| Town | `SM_Bld_House_Roof_EndCap_TopShort_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_EndCap_TopShort_01.fbx` |
| Town | `SM_Bld_House_Roof_End_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_End_01.fbx` |
| Town | `SM_Bld_House_Roof_End_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_End_03.fbx` |
| Town | `SM_Bld_House_Roof_End_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_End_04.fbx` |
| Town | `SM_Bld_House_Roof_FlatLip_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_FlatLip_01.fbx` |
| Town | `SM_Bld_House_Roof_FlatLip_01Shape` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_FlatLip_01Shape.fbx` |
| Town | `SM_Bld_House_Roof_FlatLip_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_FlatLip_Corner_01.fbx` |
| Town | `SM_Bld_House_Roof_Flat_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Flat_01.fbx` |
| Town | `SM_Bld_House_Roof_Flat_Corner_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Flat_Corner_01.fbx` |
| Town | `SM_Bld_House_Roof_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Window_01.fbx` |
| Town | `SM_Bld_House_Roof_Window_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Roof_Window_02.fbx` |
| Town | `SM_Bld_House_Wall_GarageDoor_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Wall_GarageDoor_02.fbx` |
| Town | `SM_Bld_House_Window_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_01.fbx` |
| Town | `SM_Bld_House_Window_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_02.fbx` |
| Town | `SM_Bld_House_Window_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_03.fbx` |
| Town | `SM_Bld_House_Window_04` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_04.fbx` |
| Town | `SM_Bld_House_Window_05` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_05.fbx` |
| Town | `SM_Bld_House_Window_Blinds_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_Blinds_01.fbx` |
| Town | `SM_Bld_House_Window_Blinds_Closed_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_Blinds_Closed_01.fbx` |
| Town | `SM_Bld_House_Window_Curtains_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_Curtains_01.fbx` |
| Town | `SM_Bld_House_Window_Curtains_Closed_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_Curtains_Closed_01.fbx` |
| Town | `SM_Bld_House_Window_Shutters_Closed_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_Shutters_Closed_01.fbx` |
| Town | `SM_Bld_House_Window_Shutters_Open_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_House_Window_Shutters_Open_01.fbx` |
| Town | `SM_Bld_Shop_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Shop_01.fbx` |
| Town | `SM_Bld_Shop_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Shop_02.fbx` |
| Town | `SM_Bld_Shop_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Shop_03.fbx` |
| Town | `SM_Bld_Shop_Concrete_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Shop_Concrete_01.fbx` |
| Town | `SM_Bld_Shop_Sign_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Shop_Sign_01.fbx` |
| Town | `SM_Bld_Skylight_01` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Skylight_01.fbx` |
| Town | `SM_Bld_Skylight_02` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Skylight_02.fbx` |
| Town | `SM_Bld_Skylight_03` | Building parts (office/town houses): later jobs after E2 | `FBX/SM_Bld_Skylight_03.fbx` |
| Town | `SM_Env_Bush_01` | Street and garden scenery | `FBX/SM_Env_Bush_01.fbx` |
| Town | `SM_Env_Bush_02` | Street and garden scenery | `FBX/SM_Env_Bush_02.fbx` |
| Town | `SM_Env_Bush_03` | Street and garden scenery | `FBX/SM_Env_Bush_03.fbx` |
| Town | `SM_Env_Bush_04` | Street and garden scenery | `FBX/SM_Env_Bush_04.fbx` |
| Town | `SM_Env_Concrete_Base_01` | Street and garden scenery | `FBX/SM_Env_Concrete_Base_01.fbx` |
| Town | `SM_Env_Driveway_01` | Street and garden scenery | `FBX/SM_Env_Driveway_01.fbx` |
| Town | `SM_Env_Driveway_PathBoth_01` | Street and garden scenery | `FBX/SM_Env_Driveway_PathBoth_01.fbx` |
| Town | `SM_Env_Driveway_PathLeft_01` | Street and garden scenery | `FBX/SM_Env_Driveway_PathLeft_01.fbx` |
| Town | `SM_Env_Driveway_PathRight_01` | Street and garden scenery | `FBX/SM_Env_Driveway_PathRight_01.fbx` |
| Town | `SM_Env_Driveway_Wide_01` | Street and garden scenery | `FBX/SM_Env_Driveway_Wide_01.fbx` |
| Town | `SM_Env_Driveway_Wide_PathBoth_01` | Street and garden scenery | `FBX/SM_Env_Driveway_Wide_PathBoth_01.fbx` |
| Town | `SM_Env_Driveway_Wide_PathLeft_01` | Street and garden scenery | `FBX/SM_Env_Driveway_Wide_PathLeft_01.fbx` |
| Town | `SM_Env_Driveway_Wide_PathRight_01` | Street and garden scenery | `FBX/SM_Env_Driveway_Wide_PathRight_01.fbx` |
| Town | `SM_Env_Fence_White_Gate_01` | Street and garden scenery | `FBX/SM_Env_Fence_White_Gate_01.fbx` |
| Town | `SM_Env_Fence_White_Post_01` | Street and garden scenery | `FBX/SM_Env_Fence_White_Post_01.fbx` |
| Town | `SM_Env_Fence_White_Straight_01` | Street and garden scenery | `FBX/SM_Env_Fence_White_Straight_01.fbx` |
| Town | `SM_Env_Fence_Wood_Gate_01` | Street and garden scenery | `FBX/SM_Env_Fence_Wood_Gate_01.fbx` |
| Town | `SM_Env_Fence_Wood_Post_01` | Street and garden scenery | `FBX/SM_Env_Fence_Wood_Post_01.fbx` |
| Town | `SM_Env_Fence_Wood_Straight_01` | Street and garden scenery | `FBX/SM_Env_Fence_Wood_Straight_01.fbx` |
| Town | `SM_Env_FlowerPatch_01` | Street and garden scenery | `FBX/SM_Env_FlowerPatch_01.fbx` |
| Town | `SM_Env_FlowerPatch_02` | Street and garden scenery | `FBX/SM_Env_FlowerPatch_02.fbx` |
| Town | `SM_Env_FlowerPatch_03` | Street and garden scenery | `FBX/SM_Env_FlowerPatch_03.fbx` |
| Town | `SM_Env_Garden_Corner_01` | Street and garden scenery | `FBX/SM_Env_Garden_Corner_01.fbx` |
| Town | `SM_Env_Garden_Corner_02` | Street and garden scenery | `FBX/SM_Env_Garden_Corner_02.fbx` |
| Town | `SM_Env_Garden_End_01` | Street and garden scenery | `FBX/SM_Env_Garden_End_01.fbx` |
| Town | `SM_Env_Garden_Straight_01` | Street and garden scenery | `FBX/SM_Env_Garden_Straight_01.fbx` |
| Town | `SM_Env_Garden_Straight_02` | Street and garden scenery | `FBX/SM_Env_Garden_Straight_02.fbx` |
| Town | `SM_Env_Garden_TSection_01` | Street and garden scenery | `FBX/SM_Env_Garden_TSection_01.fbx` |
| Town | `SM_Env_Gardenbox_Double_01` | Street and garden scenery | `FBX/SM_Env_Gardenbox_Double_01.fbx` |
| Town | `SM_Env_Gardenbox_Single_01` | Street and garden scenery | `FBX/SM_Env_Gardenbox_Single_01.fbx` |
| Town | `SM_Env_Grass_01` | Street and garden scenery | `FBX/SM_Env_Grass_01.fbx` |
| Town | `SM_Env_Grass_02` | Street and garden scenery | `FBX/SM_Env_Grass_02.fbx` |
| Town | `SM_Env_Grass_Edge_01` | Street and garden scenery | `FBX/SM_Env_Grass_Edge_01.fbx` |
| Town | `SM_Env_Grass_Edge_02` | Street and garden scenery | `FBX/SM_Env_Grass_Edge_02.fbx` |
| Town | `SM_Env_Grass_Edge_03` | Street and garden scenery | `FBX/SM_Env_Grass_Edge_03.fbx` |
| Town | `SM_Env_Grass_Patch_01` | Street and garden scenery | `FBX/SM_Env_Grass_Patch_01.fbx` |
| Town | `SM_Env_Grass_Patch_02` | Street and garden scenery | `FBX/SM_Env_Grass_Patch_02.fbx` |
| Town | `SM_Env_Grass_Patch_03` | Street and garden scenery | `FBX/SM_Env_Grass_Patch_03.fbx` |
| Town | `SM_Env_Grass_Patch_04` | Street and garden scenery | `FBX/SM_Env_Grass_Patch_04.fbx` |
| Town | `SM_Env_Hedge_01` | Street and garden scenery | `FBX/SM_Env_Hedge_01.fbx` |
| Town | `SM_Env_Hedge_02` | Street and garden scenery | `FBX/SM_Env_Hedge_02.fbx` |
| Town | `SM_Env_Hedge_03` | Street and garden scenery | `FBX/SM_Env_Hedge_03.fbx` |
| Town | `SM_Env_PathBlock_01` | Street and garden scenery | `FBX/SM_Env_PathBlock_01.fbx` |
| Town | `SM_Env_PathRight_01` | Street and garden scenery | `FBX/SM_Env_PathRight_01.fbx` |
| Town | `SM_Env_Path_01` | Street and garden scenery | `FBX/SM_Env_Path_01.fbx` |
| Town | `SM_Env_Path_02` | Street and garden scenery | `FBX/SM_Env_Path_02.fbx` |
| Town | `SM_Env_Path_DoorLeft_01` | Street and garden scenery | `FBX/SM_Env_Path_DoorLeft_01.fbx` |
| Town | `SM_Env_Path_DoorLeft_02` | Street and garden scenery | `FBX/SM_Env_Path_DoorLeft_02.fbx` |
| Town | `SM_Env_Path_Door_01` | Street and garden scenery | `FBX/SM_Env_Path_Door_01.fbx` |
| Town | `SM_Env_Plant_Cabbage_01` | Street and garden scenery | `FBX/SM_Env_Plant_Cabbage_01.fbx` |
| Town | `SM_Env_Plant_Carrot_01` | Street and garden scenery | `FBX/SM_Env_Plant_Carrot_01.fbx` |
| Town | `SM_Env_Plant_Corn_01` | Street and garden scenery | `FBX/SM_Env_Plant_Corn_01.fbx` |
| Town | `SM_Env_Plant_Lettuce_01` | Street and garden scenery | `FBX/SM_Env_Plant_Lettuce_01.fbx` |
| Town | `SM_Env_Plant_Onion_01` | Street and garden scenery | `FBX/SM_Env_Plant_Onion_01.fbx` |
| Town | `SM_Env_Plant_Pumpkin_01` | Street and garden scenery | `FBX/SM_Env_Plant_Pumpkin_01.fbx` |
| Town | `SM_Env_Plant_Tomato_01` | Street and garden scenery | `FBX/SM_Env_Plant_Tomato_01.fbx` |
| Town | `SM_Env_Plant_Vege_01` | Street and garden scenery | `FBX/SM_Env_Plant_Vege_01.fbx` |
| Town | `SM_Env_Plant_Vege_02` | Street and garden scenery | `FBX/SM_Env_Plant_Vege_02.fbx` |
| Town | `SM_Env_Road_01` | Street and garden scenery | `FBX/SM_Env_Road_01.fbx` |
| Town | `SM_Env_Road_Corner_End_02` | Street and garden scenery | `FBX/SM_Env_Road_Corner_End_02.fbx` |
| Town | `SM_Env_Road_Crossing_01` | Street and garden scenery | `FBX/SM_Env_Road_Crossing_01.fbx` |
| Town | `SM_Env_Road_Crossing_02` | Street and garden scenery | `FBX/SM_Env_Road_Crossing_02.fbx` |
| Town | `SM_Env_Road_Parking_01` | Street and garden scenery | `FBX/SM_Env_Road_Parking_01.fbx` |
| Town | `SM_Env_Road_Patch_01` | Street and garden scenery | `FBX/SM_Env_Road_Patch_01.fbx` |
| Town | `SM_Env_Road_SpeedBump_01` | Street and garden scenery | `FBX/SM_Env_Road_SpeedBump_01.fbx` |
| Town | `SM_Env_Road_SpeedBump_02` | Street and garden scenery | `FBX/SM_Env_Road_SpeedBump_02.fbx` |
| Town | `SM_Env_Sidewalk_Corner_01` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Corner_01.fbx` |
| Town | `SM_Env_Sidewalk_Corner_02` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Corner_02.fbx` |
| Town | `SM_Env_Sidewalk_Corner_03` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Corner_03.fbx` |
| Town | `SM_Env_Sidewalk_Corner_04` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Corner_04.fbx` |
| Town | `SM_Env_Sidewalk_Corner_05` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Corner_05.fbx` |
| Town | `SM_Env_Sidewalk_Corner_End_01` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Corner_End_01.fbx` |
| Town | `SM_Env_Sidewalk_Corner_End_02` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Corner_End_02.fbx` |
| Town | `SM_Env_Sidewalk_Corner_End_03` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Corner_End_03.fbx` |
| Town | `SM_Env_Sidewalk_Crossing_01` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Crossing_01.fbx` |
| Town | `SM_Env_Sidewalk_Crossing_02` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Crossing_02.fbx` |
| Town | `SM_Env_Sidewalk_Driveway_01` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Driveway_01.fbx` |
| Town | `SM_Env_Sidewalk_Driveway_Wide_01` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Driveway_Wide_01.fbx` |
| Town | `SM_Env_Sidewalk_Straight_01` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Straight_01.fbx` |
| Town | `SM_Env_Sidewalk_Straight_02` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Straight_02.fbx` |
| Town | `SM_Env_Sidewalk_Straight_03` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Straight_03.fbx` |
| Town | `SM_Env_Sidewalk_Straight_04` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Straight_04.fbx` |
| Town | `SM_Env_Sidewalk_Straight_08` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Straight_08.fbx` |
| Town | `SM_Env_Sidewalk_Straight_Path_01` | Street and garden scenery | `FBX/SM_Env_Sidewalk_Straight_Path_01.fbx` |
| Town | `SM_Env_Tree_01` | Street and garden scenery | `FBX/SM_Env_Tree_01.fbx` |
| Town | `SM_Env_Tree_02` | Street and garden scenery | `FBX/SM_Env_Tree_02.fbx` |
| Town | `SM_Env_Tree_02_Framed` | Street and garden scenery | `FBX/SM_Env_Tree_02_Framed.fbx` |
| Town | `SM_Env_Tree_03` | Street and garden scenery | `FBX/SM_Env_Tree_03.fbx` |
| Town | `SM_Env_Tree_03_Framed` | Street and garden scenery | `FBX/SM_Env_Tree_03_Framed.fbx` |
| Town | `SM_Env_Tree_Base_01` | Street and garden scenery | `FBX/SM_Env_Tree_Base_01.fbx` |
| Town | `SM_Env_Tree_DirtPile_01` | Street and garden scenery | `FBX/SM_Env_Tree_DirtPile_01.fbx` |
| Town | `SM_Env_Tree_Large_01` | Street and garden scenery | `FBX/SM_Env_Tree_Large_01.fbx` |
| Town | `SM_Env_Tree_Pine_01` | Street and garden scenery | `FBX/SM_Env_Tree_Pine_01.fbx` |
| Town | `SM_Env_Tree_Pine_02` | Street and garden scenery | `FBX/SM_Env_Tree_Pine_02.fbx` |
| Town | `SM_Env_Tree_Tall_01` | Street and garden scenery | `FBX/SM_Env_Tree_Tall_01.fbx` |
| Town | `SM_Env_Tree_Tall_02` | Street and garden scenery | `FBX/SM_Env_Tree_Tall_02.fbx` |
| Town | `SM_Generic_Cloud_01` | No part yet | `FBX/SM_Generic_Cloud_01.fbx` |
| Town | `SM_Generic_Cloud_02` | No part yet | `FBX/SM_Generic_Cloud_02.fbx` |
| Town | `SM_Generic_Cloud_03` | No part yet | `FBX/SM_Generic_Cloud_03.fbx` |
| Town | `SM_Generic_Cloud_04` | No part yet | `FBX/SM_Generic_Cloud_04.fbx` |
| Town | `SM_Generic_Cloud_05` | No part yet | `FBX/SM_Generic_Cloud_05.fbx` |
| Town | `SM_Generic_Ground_01` | No part yet | `FBX/SM_Generic_Ground_01.fbx` |
| Town | `SM_Generic_Ground_02` | No part yet | `FBX/SM_Generic_Ground_02.fbx` |
| Town | `SM_Generic_Ground_03` | No part yet | `FBX/SM_Generic_Ground_03.fbx` |
| Town | `SM_Generic_Ground_04` | No part yet | `FBX/SM_Generic_Ground_04.fbx` |
| Town | `SM_Generic_Ground_Flat_01` | No part yet | `FBX/SM_Generic_Ground_Flat_01.fbx` |
| Town | `SM_Generic_Ground_Tile_01` | No part yet | `FBX/SM_Generic_Ground_Tile_01.fbx` |
| Town | `SM_Generic_Mountains_Grass_01` | No part yet | `FBX/SM_Generic_Mountains_Grass_01.fbx` |
| Town | `SM_Generic_Mountains_Grass_02` | No part yet | `FBX/SM_Generic_Mountains_Grass_02.fbx` |
| Town | `SM_Generic_Mountains_Snow_01` | No part yet | `FBX/SM_Generic_Mountains_Snow_01.fbx` |
| Town | `SM_Generic_Mountains_Soft_01` | No part yet | `FBX/SM_Generic_Mountains_Soft_01.fbx` |
| Town | `SM_Generic_Ocean_Tile_Bumps_01` | No part yet | `FBX/SM_Generic_Ocean_Tile_Bumps_01.fbx` |
| Town | `SM_Generic_Ocean_Tile_Flat_01` | No part yet | `FBX/SM_Generic_Ocean_Tile_Flat_01.fbx` |
| Town | `SM_Generic_Small_Rocks_01` | No part yet | `FBX/SM_Generic_Small_Rocks_01.fbx` |
| Town | `SM_Generic_Small_Rocks_02` | No part yet | `FBX/SM_Generic_Small_Rocks_02.fbx` |
| Town | `SM_Generic_Small_Rocks_03` | No part yet | `FBX/SM_Generic_Small_Rocks_03.fbx` |
| Town | `SM_Generic_Small_Rocks_04` | No part yet | `FBX/SM_Generic_Small_Rocks_04.fbx` |
| Town | `SM_Generic_Small_Rocks_05` | No part yet | `FBX/SM_Generic_Small_Rocks_05.fbx` |
| Town | `SM_Generic_TreeDead_01` | No part yet | `FBX/SM_Generic_TreeDead_01.fbx` |
| Town | `SM_Generic_TreeStump_01` | No part yet | `FBX/SM_Generic_TreeStump_01.fbx` |
| Town | `SM_Generic_Tree_01` | No part yet | `FBX/SM_Generic_Tree_01.fbx` |
| Town | `SM_Generic_Tree_02` | No part yet | `FBX/SM_Generic_Tree_02.fbx` |
| Town | `SM_Generic_Tree_03` | No part yet | `FBX/SM_Generic_Tree_03.fbx` |
| Town | `SM_Generic_Tree_04` | No part yet | `FBX/SM_Generic_Tree_04.fbx` |
| Town | `SM_Generic_Tree_Patch_01` | No part yet | `FBX/SM_Generic_Tree_Patch_01.fbx` |
| Town | `SM_Generic_Tree_Patch_02` | No part yet | `FBX/SM_Generic_Tree_Patch_02.fbx` |
| Town | `SM_Gerneric_Grass_Patch_01` | No part yet | `FBX/SM_Gerneric_Grass_Patch_01.fbx` |
| Town | `SM_Gerneric_Grass_Patch_02` | No part yet | `FBX/SM_Gerneric_Grass_Patch_02.fbx` |
| Town | `SM_Gerneric_Grass_Patch_03` | No part yet | `FBX/SM_Gerneric_Grass_Patch_03.fbx` |
| Town | `SM_Item_Alcohol_01` | Small items lying in houses | `FBX/SM_Item_Alcohol_01.fbx` |
| Town | `SM_Item_Alcohol_02` | Small items lying in houses | `FBX/SM_Item_Alcohol_02.fbx` |
| Town | `SM_Item_Alcohol_03` | Small items lying in houses | `FBX/SM_Item_Alcohol_03.fbx` |
| Town | `SM_Item_Ball_American_01` | Small items lying in houses | `FBX/SM_Item_Ball_American_01.fbx` |
| Town | `SM_Item_Ball_Soccer_01` | Small items lying in houses | `FBX/SM_Item_Ball_Soccer_01.fbx` |
| Town | `SM_Item_BeerCup_01` | Small items lying in houses | `FBX/SM_Item_BeerCup_01.fbx` |
| Town | `SM_Item_Blade_01` | Small items lying in houses | `FBX/SM_Item_Blade_01.fbx` |
| Town | `SM_Item_Boxcutter_01` | Small items lying in houses | `FBX/SM_Item_Boxcutter_01.fbx` |
| Town | `SM_Item_Bread_01` | Small items lying in houses | `FBX/SM_Item_Bread_01.fbx` |
| Town | `SM_Item_Brush_01` | Small items lying in houses | `FBX/SM_Item_Brush_01.fbx` |
| Town | `SM_Item_Brush_02` | Small items lying in houses | `FBX/SM_Item_Brush_02.fbx` |
| Town | `SM_Item_Can_01` | Small items lying in houses | `FBX/SM_Item_Can_01.fbx` |
| Town | `SM_Item_Can_02` | Small items lying in houses | `FBX/SM_Item_Can_02.fbx` |
| Town | `SM_Item_Chisel_01` | Small items lying in houses | `FBX/SM_Item_Chisel_01.fbx` |
| Town | `SM_Item_Corn_01` | Small items lying in houses | `FBX/SM_Item_Corn_01.fbx` |
| Town | `SM_Item_Cup_01` | Small items lying in houses | `FBX/SM_Item_Cup_01.fbx` |
| Town | `SM_Item_Cutlery_Fork_01` | Small items lying in houses | `FBX/SM_Item_Cutlery_Fork_01.fbx` |
| Town | `SM_Item_Cutlery_Knife_01` | Small items lying in houses | `FBX/SM_Item_Cutlery_Knife_01.fbx` |
| Town | `SM_Item_Cutlery_Spoon_01` | Small items lying in houses | `FBX/SM_Item_Cutlery_Spoon_01.fbx` |
| Town | `SM_Item_Drill_01` | Small items lying in houses | `FBX/SM_Item_Drill_01.fbx` |
| Town | `SM_Item_Drink_01` | Small items lying in houses | `FBX/SM_Item_Drink_01.fbx` |
| Town | `SM_Item_Drink_02` | Small items lying in houses | `FBX/SM_Item_Drink_02.fbx` |
| Town | `SM_Item_Drink_03` | Small items lying in houses | `FBX/SM_Item_Drink_03.fbx` |
| Town | `SM_Item_Drink_04` | Small items lying in houses | `FBX/SM_Item_Drink_04.fbx` |
| Town | `SM_Item_Drink_Glass_01` | Small items lying in houses | `FBX/SM_Item_Drink_Glass_01.fbx` |
| Town | `SM_Item_Drink_Glass_02` | Small items lying in houses | `FBX/SM_Item_Drink_Glass_02.fbx` |
| Town | `SM_Item_Frisbee_01` | Small items lying in houses | `FBX/SM_Item_Frisbee_01.fbx` |
| Town | `SM_Item_Garden_Fork_01` | Small items lying in houses | `FBX/SM_Item_Garden_Fork_01.fbx` |
| Town | `SM_Item_Garden_Trowel_01` | Small items lying in houses | `FBX/SM_Item_Garden_Trowel_01.fbx` |
| Town | `SM_Item_Garden_Trowel_02` | Small items lying in houses | `FBX/SM_Item_Garden_Trowel_02.fbx` |
| Town | `SM_Item_GlassCup_01` | Small items lying in houses | `FBX/SM_Item_GlassCup_01.fbx` |
| Town | `SM_Item_GlassCup_02` | Small items lying in houses | `FBX/SM_Item_GlassCup_02.fbx` |
| Town | `SM_Item_Hacksaw_01` | Small items lying in houses | `FBX/SM_Item_Hacksaw_01.fbx` |
| Town | `SM_Item_Hacksaw_02` | Small items lying in houses | `FBX/SM_Item_Hacksaw_02.fbx` |
| Town | `SM_Item_Hammer_01` | Small items lying in houses | `FBX/SM_Item_Hammer_01.fbx` |
| Town | `SM_Item_Hammer_02` | Small items lying in houses | `FBX/SM_Item_Hammer_02.fbx` |
| Town | `SM_Item_Hammer_03` | Small items lying in houses | `FBX/SM_Item_Hammer_03.fbx` |
| Town | `SM_Item_JuiceJug_01` | Small items lying in houses | `FBX/SM_Item_JuiceJug_01.fbx` |
| Town | `SM_Item_Mallet_01` | Small items lying in houses | `FBX/SM_Item_Mallet_01.fbx` |
| Town | `SM_Item_Mallet_02` | Small items lying in houses | `FBX/SM_Item_Mallet_02.fbx` |
| Town | `SM_Item_Mouthwash_01` | Small items lying in houses | `FBX/SM_Item_Mouthwash_01.fbx` |
| Town | `SM_Item_Mug_01` | Small items lying in houses | `FBX/SM_Item_Mug_01.fbx` |
| Town | `SM_Item_Nails_01` | Small items lying in houses | `FBX/SM_Item_Nails_01.fbx` |
| Town | `SM_Item_Onion_01` | Small items lying in houses | `FBX/SM_Item_Onion_01.fbx` |
| Town | `SM_Item_Pizza_Box_01` | Small items lying in houses | `FBX/SM_Item_Pizza_Box_01.fbx` |
| Town | `SM_Item_Pumpkin_01` | Small items lying in houses | `FBX/SM_Item_Pumpkin_01.fbx` |
| Town | `SM_Item_Sausage_Bun_01` | Small items lying in houses | `FBX/SM_Item_Sausage_Bun_01.fbx` |
| Town | `SM_Item_Sausage_Cooked_01` | Small items lying in houses | `FBX/SM_Item_Sausage_Cooked_01.fbx` |
| Town | `SM_Item_Sausage_Raw_01` | Small items lying in houses | `FBX/SM_Item_Sausage_Raw_01.fbx` |
| Town | `SM_Item_Saw_01` | Small items lying in houses | `FBX/SM_Item_Saw_01.fbx` |
| Town | `SM_Item_Scrapper_01` | Small items lying in houses | `FBX/SM_Item_Scrapper_01.fbx` |
| Town | `SM_Item_Screwdriver_01` | Small items lying in houses | `FBX/SM_Item_Screwdriver_01.fbx` |
| Town | `SM_Item_Screwdriver_02` | Small items lying in houses | `FBX/SM_Item_Screwdriver_02.fbx` |
| Town | `SM_Item_Soap_01` | Small items lying in houses | `FBX/SM_Item_Soap_01.fbx` |
| Town | `SM_Item_Soap_02` | Small items lying in houses | `FBX/SM_Item_Soap_02.fbx` |
| Town | `SM_Item_Spanner_01` | Small items lying in houses | `FBX/SM_Item_Spanner_01.fbx` |
| Town | `SM_Item_Spanner_02` | Small items lying in houses | `FBX/SM_Item_Spanner_02.fbx` |
| Town | `SM_Item_ToiletRoll_01` | Small items lying in houses | `FBX/SM_Item_ToiletRoll_01.fbx` |
| Town | `SM_Item_ToiletRoll_02` | Small items lying in houses | `FBX/SM_Item_ToiletRoll_02.fbx` |
| Town | `SM_Item_ToiletRoll_03` | Small items lying in houses | `FBX/SM_Item_ToiletRoll_03.fbx` |
| Town | `SM_Item_ToiletRoll_04` | Small items lying in houses | `FBX/SM_Item_ToiletRoll_04.fbx` |
| Town | `SM_Item_ToiletRoll_Mounted_01` | Small items lying in houses | `FBX/SM_Item_ToiletRoll_Mounted_01.fbx` |
| Town | `SM_Item_Tomato_01` | Small items lying in houses | `FBX/SM_Item_Tomato_01.fbx` |
| Town | `SM_Item_ToolBox_01` | Small items lying in houses | `FBX/SM_Item_ToolBox_01.fbx` |
| Town | `SM_Item_Toothbrush_01` | Small items lying in houses | `FBX/SM_Item_Toothbrush_01.fbx` |
| Town | `SM_Item_Toothbrush_02` | Small items lying in houses | `FBX/SM_Item_Toothbrush_02.fbx` |
| Town | `SM_Item_Toothbrush_Cup_01` | Small items lying in houses | `FBX/SM_Item_Toothbrush_Cup_01.fbx` |
| Town | `SM_Item_Toothpaste_01` | Small items lying in houses | `FBX/SM_Item_Toothpaste_01.fbx` |
| Town | `SM_Item_WateringCan_01` | Small items lying in houses | `FBX/SM_Item_WateringCan_01.fbx` |
| Town | `SM_Item_Wirecutter_01` | Small items lying in houses | `FBX/SM_Item_Wirecutter_01.fbx` |
| Town | `SM_Item_Wirecutter_02` | Small items lying in houses | `FBX/SM_Item_Wirecutter_02.fbx` |
| Town | `SM_Item_Wrench_01` | Small items lying in houses | `FBX/SM_Item_Wrench_01.fbx` |
| Town | `SM_Prop_AirVent_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_AirVent_03.fbx` |
| Town | `SM_Prop_Airvent_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Airvent_01.fbx` |
| Town | `SM_Prop_Airvent_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Airvent_02.fbx` |
| Town | `SM_Prop_Airvent_Flat_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Airvent_Flat_01.fbx` |
| Town | `SM_Prop_Antenna_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Antenna_01.fbx` |
| Town | `SM_Prop_Art_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_01.fbx` |
| Town | `SM_Prop_Art_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_02.fbx` |
| Town | `SM_Prop_Art_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_03.fbx` |
| Town | `SM_Prop_Art_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_04.fbx` |
| Town | `SM_Prop_Art_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_05.fbx` |
| Town | `SM_Prop_Art_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_06.fbx` |
| Town | `SM_Prop_Art_07` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_07.fbx` |
| Town | `SM_Prop_Art_08` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_08.fbx` |
| Town | `SM_Prop_Art_09` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_09.fbx` |
| Town | `SM_Prop_Art_Standing_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_Standing_01.fbx` |
| Town | `SM_Prop_Art_Standing_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_Standing_02.fbx` |
| Town | `SM_Prop_Art_Standing_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Art_Standing_03.fbx` |
| Town | `SM_Prop_BabyCot_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BabyCot_01.fbx` |
| Town | `SM_Prop_Barbeque_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Barbeque_01.fbx` |
| Town | `SM_Prop_Barrel_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Barrel_01.fbx` |
| Town | `SM_Prop_Bath_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bath_01.fbx` |
| Town | `SM_Prop_Bath_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bath_02.fbx` |
| Town | `SM_Prop_BathroomRug_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BathroomRug_01.fbx` |
| Town | `SM_Prop_BathroomRug_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BathroomRug_02.fbx` |
| Town | `SM_Prop_BathroomSink_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BathroomSink_01.fbx` |
| Town | `SM_Prop_BathroomSink_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BathroomSink_02.fbx` |
| Town | `SM_Prop_BedsideTable_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BedsideTable_01.fbx` |
| Town | `SM_Prop_BikeStand_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BikeStand_01.fbx` |
| Town | `SM_Prop_BirdBath_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BirdBath_01.fbx` |
| Town | `SM_Prop_BookOpen_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BookOpen_01.fbx` |
| Town | `SM_Prop_Book_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_01.fbx` |
| Town | `SM_Prop_Book_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_02.fbx` |
| Town | `SM_Prop_Book_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_03.fbx` |
| Town | `SM_Prop_Book_Group_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_01.fbx` |
| Town | `SM_Prop_Book_Group_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_02.fbx` |
| Town | `SM_Prop_Book_Group_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_03.fbx` |
| Town | `SM_Prop_Book_Group_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_04.fbx` |
| Town | `SM_Prop_Book_Group_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_05.fbx` |
| Town | `SM_Prop_Book_Group_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_06.fbx` |
| Town | `SM_Prop_Book_Group_07` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_07.fbx` |
| Town | `SM_Prop_Book_Group_08` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_08.fbx` |
| Town | `SM_Prop_Book_Group_09` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Book_Group_09.fbx` |
| Town | `SM_Prop_Brazier_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Brazier_01.fbx` |
| Town | `SM_Prop_BreadBin_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_BreadBin_01.fbx` |
| Town | `SM_Prop_Bucket_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Bucket_01.fbx` |
| Town | `SM_Prop_Cake_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cake_01.fbx` |
| Town | `SM_Prop_Cake_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cake_02.fbx` |
| Town | `SM_Prop_Cake_Slice_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cake_Slice_01.fbx` |
| Town | `SM_Prop_Cake_Slice_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cake_Slice_02.fbx` |
| Town | `SM_Prop_Candles_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Candles_01.fbx` |
| Town | `SM_Prop_Candles_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Candles_02.fbx` |
| Town | `SM_Prop_Candles_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Candles_03.fbx` |
| Town | `SM_Prop_Cart_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cart_01.fbx` |
| Town | `SM_Prop_CeilingExit_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingExit_01.fbx` |
| Town | `SM_Prop_CeilingFan_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingFan_01.fbx` |
| Town | `SM_Prop_CeilingLight_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingLight_01.fbx` |
| Town | `SM_Prop_CeilingLight_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingLight_02.fbx` |
| Town | `SM_Prop_CeilingLight_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingLight_03.fbx` |
| Town | `SM_Prop_CeilingLight_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingLight_04.fbx` |
| Town | `SM_Prop_CeilingLight_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingLight_05.fbx` |
| Town | `SM_Prop_CeilingLight_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CeilingLight_06.fbx` |
| Town | `SM_Prop_Cheese_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cheese_01.fbx` |
| Town | `SM_Prop_Church_Pew_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Church_Pew_01.fbx` |
| Town | `SM_Prop_Church_Stand_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Church_Stand_01.fbx` |
| Town | `SM_Prop_Clock_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Clock_01.fbx` |
| Town | `SM_Prop_Clock_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Clock_02.fbx` |
| Town | `SM_Prop_CoffeeTable_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoffeeTable_01.fbx` |
| Town | `SM_Prop_CoffeeTable_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CoffeeTable_02.fbx` |
| Town | `SM_Prop_Compost_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Compost_01.fbx` |
| Town | `SM_Prop_CookingPot_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CookingPot_01.fbx` |
| Town | `SM_Prop_Cooler_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cooler_01.fbx` |
| Town | `SM_Prop_Cushion_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cushion_01.fbx` |
| Town | `SM_Prop_Cushion_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cushion_02.fbx` |
| Town | `SM_Prop_Cushion_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Cushion_03.fbx` |
| Town | `SM_Prop_CuttingBoard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_CuttingBoard_01.fbx` |
| Town | `SM_Prop_DVDStack_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DVDStack_01.fbx` |
| Town | `SM_Prop_DVDStack_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DVDStack_02.fbx` |
| Town | `SM_Prop_Deckchair_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Deckchair_01.fbx` |
| Town | `SM_Prop_Deckchair_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Deckchair_02.fbx` |
| Town | `SM_Prop_Deckchair_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Deckchair_03.fbx` |
| Town | `SM_Prop_Deckchair_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Deckchair_04.fbx` |
| Town | `SM_Prop_DeskChair_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_DeskChair_01.fbx` |
| Town | `SM_Prop_Doghouse_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Doghouse_01.fbx` |
| Town | `SM_Prop_Drain_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Drain_01.fbx` |
| Town | `SM_Prop_Drawers_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Drawers_01.fbx` |
| Town | `SM_Prop_ElectricalCover_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ElectricalCover_01.fbx` |
| Town | `SM_Prop_Fireplace_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fireplace_01.fbx` |
| Town | `SM_Prop_Fireplace_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fireplace_02.fbx` |
| Town | `SM_Prop_Flag_Wall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flag_Wall_01.fbx` |
| Town | `SM_Prop_Flamingo_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flamingo_01.fbx` |
| Town | `SM_Prop_FloorMat_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FloorMat_01.fbx` |
| Town | `SM_Prop_Flowers_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flowers_01.fbx` |
| Town | `SM_Prop_Flowers_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flowers_02.fbx` |
| Town | `SM_Prop_Flowers_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Flowers_03.fbx` |
| Town | `SM_Prop_ForSaleSign_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ForSaleSign_01.fbx` |
| Town | `SM_Prop_Fountain_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fountain_01.fbx` |
| Town | `SM_Prop_Fountain_Base_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Fountain_Base_01.fbx` |
| Town | `SM_Prop_FruitBowl_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_FruitBowl_01.fbx` |
| Town | `SM_Prop_Game_Console_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Game_Console_01.fbx` |
| Town | `SM_Prop_Game_Console_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Game_Console_02.fbx` |
| Town | `SM_Prop_Game_Console_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Game_Console_03.fbx` |
| Town | `SM_Prop_Game_Controller_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Game_Controller_01.fbx` |
| Town | `SM_Prop_GardenMarker_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GardenMarker_01.fbx` |
| Town | `SM_Prop_Gaspump_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Gaspump_01.fbx` |
| Town | `SM_Prop_Gaspump_Base_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Gaspump_Base_01.fbx` |
| Town | `SM_Prop_Gaspump_Cover_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Gaspump_Cover_01.fbx` |
| Town | `SM_Prop_GlassesStand_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_GlassesStand_01.fbx` |
| Town | `SM_Prop_Globe_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Globe_01.fbx` |
| Town | `SM_Prop_Heater_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Heater_01.fbx` |
| Town | `SM_Prop_Heater_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Heater_02.fbx` |
| Town | `SM_Prop_Hoop_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Hoop_01.fbx` |
| Town | `SM_Prop_Hoop_Child_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Hoop_Child_01.fbx` |
| Town | `SM_Prop_HoseReel_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HoseReel_01.fbx` |
| Town | `SM_Prop_HotdogHeater_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_HotdogHeater_01.fbx` |
| Town | `SM_Prop_Icecream_Freezer_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Icecream_Freezer_01.fbx` |
| Town | `SM_Prop_Jar_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Jar_01.fbx` |
| Town | `SM_Prop_Jar_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Jar_02.fbx` |
| Town | `SM_Prop_Keg_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Keg_01.fbx` |
| Town | `SM_Prop_Kitchen_CounterCorner_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_CounterCorner_01.fbx` |
| Town | `SM_Prop_Kitchen_CounterEnd_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_CounterEnd_01.fbx` |
| Town | `SM_Prop_Kitchen_CounterSink_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_CounterSink_01.fbx` |
| Town | `SM_Prop_Kitchen_CounterWashing_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_CounterWashing_01.fbx` |
| Town | `SM_Prop_Kitchen_Counter_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_Counter_01.fbx` |
| Town | `SM_Prop_Kitchen_Counter_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_Counter_02.fbx` |
| Town | `SM_Prop_Kitchen_Extractor_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Kitchen_Extractor_01.fbx` |
| Town | `SM_Prop_Ladder_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Ladder_01.fbx` |
| Town | `SM_Prop_LaundryBin_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_LaundryBin_01.fbx` |
| Town | `SM_Prop_LaundryBin_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_LaundryBin_02.fbx` |
| Town | `SM_Prop_LaundryBox_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_LaundryBox_01.fbx` |
| Town | `SM_Prop_Laundry_Pile_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Laundry_Pile_01.fbx` |
| Town | `SM_Prop_Laundry_Sink_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Laundry_Sink_01.fbx` |
| Town | `SM_Prop_Laundry_WasherFront_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Laundry_WasherFront_01.fbx` |
| Town | `SM_Prop_Laundry_WasherTop_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Laundry_WasherTop_01.fbx` |
| Town | `SM_Prop_LetterBox_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_LetterBox_01.fbx` |
| Town | `SM_Prop_LetterBox_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_LetterBox_02.fbx` |
| Town | `SM_Prop_LetterBox_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_LetterBox_03.fbx` |
| Town | `SM_Prop_Lightswitch_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Lightswitch_01.fbx` |
| Town | `SM_Prop_Lightswitch_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Lightswitch_02.fbx` |
| Town | `SM_Prop_Manhole_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Manhole_01.fbx` |
| Town | `SM_Prop_Mirror_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Mirror_01.fbx` |
| Town | `SM_Prop_Mirror_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Mirror_02.fbx` |
| Town | `SM_Prop_OutdoorOven_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_OutdoorOven_01.fbx` |
| Town | `SM_Prop_Outdoor_Heater_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Outdoor_Heater_01.fbx` |
| Town | `SM_Prop_Outdoor_Light_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Outdoor_Light_01.fbx` |
| Town | `SM_Prop_Outdoor_Light_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Outdoor_Light_02.fbx` |
| Town | `SM_Prop_Outdoor_Table_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Outdoor_Table_01.fbx` |
| Town | `SM_Prop_Outdoor_Table_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Outdoor_Table_02.fbx` |
| Town | `SM_Prop_Oven_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Oven_01.fbx` |
| Town | `SM_Prop_Pan_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pan_01.fbx` |
| Town | `SM_Prop_ParkBench_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ParkBench_01.fbx` |
| Town | `SM_Prop_PetBowl_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PetBowl_01.fbx` |
| Town | `SM_Prop_PetBowl_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PetBowl_02.fbx` |
| Town | `SM_Prop_Phone_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Phone_01.fbx` |
| Town | `SM_Prop_Piano_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Piano_01.fbx` |
| Town | `SM_Prop_Pillow_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pillow_01.fbx` |
| Town | `SM_Prop_Plate_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Plate_01.fbx` |
| Town | `SM_Prop_Plate_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Plate_02.fbx` |
| Town | `SM_Prop_Playground_Fort_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Playground_Fort_01.fbx` |
| Town | `SM_Prop_Playground_Roundabout_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Playground_Roundabout_01.fbx` |
| Town | `SM_Prop_Playground_Slide_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Playground_Slide_01.fbx` |
| Town | `SM_Prop_Playground_Swing_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Playground_Swing_01.fbx` |
| Town | `SM_Prop_Playground_Table_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Playground_Table_01.fbx` |
| Town | `SM_Prop_Pool_Aboveground_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Aboveground_01.fbx` |
| Town | `SM_Prop_Pool_Child_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Child_01.fbx` |
| Town | `SM_Prop_Pool_DivingBoard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_DivingBoard_01.fbx` |
| Town | `SM_Prop_Pool_Float_Bed_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Float_Bed_01.fbx` |
| Town | `SM_Prop_Pool_Float_Noodle_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Float_Noodle_01.fbx` |
| Town | `SM_Prop_Pool_Float_Noodle_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Float_Noodle_02.fbx` |
| Town | `SM_Prop_Pool_Float_Noodle_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Float_Noodle_03.fbx` |
| Town | `SM_Prop_Pool_Float_Ring_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Float_Ring_01.fbx` |
| Town | `SM_Prop_Pool_Float_Ring_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Float_Ring_02.fbx` |
| Town | `SM_Prop_Pool_Float_Ring_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Float_Ring_03.fbx` |
| Town | `SM_Prop_Pool_Float_Ring_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Float_Ring_04.fbx` |
| Town | `SM_Prop_Pool_Inground_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Inground_01.fbx` |
| Town | `SM_Prop_Pool_Ladder_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Ladder_01.fbx` |
| Town | `SM_Prop_Pool_Ladder_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Ladder_02.fbx` |
| Town | `SM_Prop_Pool_Spa_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pool_Spa_01.fbx` |
| Town | `SM_Prop_Pot_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_01.fbx` |
| Town | `SM_Prop_Pot_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_02.fbx` |
| Town | `SM_Prop_Pot_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_03.fbx` |
| Town | `SM_Prop_Pot_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_04.fbx` |
| Town | `SM_Prop_Pot_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_05.fbx` |
| Town | `SM_Prop_Pot_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_06.fbx` |
| Town | `SM_Prop_Pot_07` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Pot_07.fbx` |
| Town | `SM_Prop_PowerPlug_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_PowerPlug_01.fbx` |
| Town | `SM_Prop_Propane_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Propane_01.fbx` |
| Town | `SM_Prop_Propane_Tall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Propane_Tall_01.fbx` |
| Town | `SM_Prop_Propane_Tall_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Propane_Tall_02.fbx` |
| Town | `SM_Prop_Propanel_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Propanel_01.fbx` |
| Town | `SM_Prop_Propanel_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Propanel_02.fbx` |
| Town | `SM_Prop_RubbishBin_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_RubbishBin_01.fbx` |
| Town | `SM_Prop_RubbishBin_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_RubbishBin_02.fbx` |
| Town | `SM_Prop_RubbishBin_Small_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_RubbishBin_Small_01.fbx` |
| Town | `SM_Prop_Rug_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rug_01.fbx` |
| Town | `SM_Prop_Rug_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rug_02.fbx` |
| Town | `SM_Prop_Rug_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Rug_03.fbx` |
| Town | `SM_Prop_Safe_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Safe_01.fbx` |
| Town | `SM_Prop_SandBucket_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SandBucket_01.fbx` |
| Town | `SM_Prop_Sandpit_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sandpit_01.fbx` |
| Town | `SM_Prop_SatelliteDish_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SatelliteDish_01.fbx` |
| Town | `SM_Prop_SatelliteDish_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SatelliteDish_02.fbx` |
| Town | `SM_Prop_Scales_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Scales_01.fbx` |
| Town | `SM_Prop_SecurityLights_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SecurityLights_01.fbx` |
| Town | `SM_Prop_ShopCheckout_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ShopCheckout_01.fbx` |
| Town | `SM_Prop_ShopCounter_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ShopCounter_01.fbx` |
| Town | `SM_Prop_ShopCounter_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ShopCounter_02.fbx` |
| Town | `SM_Prop_ShopFridge_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ShopFridge_01.fbx` |
| Town | `SM_Prop_ShopFridge_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ShopFridge_02.fbx` |
| Town | `SM_Prop_ShopShelf_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ShopShelf_01.fbx` |
| Town | `SM_Prop_ShopShelf_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ShopShelf_02.fbx` |
| Town | `SM_Prop_ShopShelf_Wall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ShopShelf_Wall_01.fbx` |
| Town | `SM_Prop_Shower_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Shower_01.fbx` |
| Town | `SM_Prop_Shower_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Shower_02.fbx` |
| Town | `SM_Prop_Sign_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_01.fbx` |
| Town | `SM_Prop_Sign_BusStop_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_BusStop_01.fbx` |
| Town | `SM_Prop_Sign_Stop_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sign_Stop_01.fbx` |
| Town | `SM_Prop_SlushieMachine_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SlushieMachine_01.fbx` |
| Town | `SM_Prop_SolarPanel_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_SolarPanel_01.fbx` |
| Town | `SM_Prop_Sprinkler_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Sprinkler_01.fbx` |
| Town | `SM_Prop_Stereo_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Stereo_01.fbx` |
| Town | `SM_Prop_Stereo_Speaker_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Stereo_Speaker_01.fbx` |
| Town | `SM_Prop_Stereo_Speaker_Large_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Stereo_Speaker_Large_01.fbx` |
| Town | `SM_Prop_Stereo_Speaker_Tall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Stereo_Speaker_Tall_01.fbx` |
| Town | `SM_Prop_Stool_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Stool_01.fbx` |
| Town | `SM_Prop_StreetSign_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_StreetSign_01.fbx` |
| Town | `SM_Prop_StreetSign_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_StreetSign_02.fbx` |
| Town | `SM_Prop_StreetSign_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_StreetSign_03.fbx` |
| Town | `SM_Prop_StreetSign_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_StreetSign_04.fbx` |
| Town | `SM_Prop_StreetSign_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_StreetSign_05.fbx` |
| Town | `SM_Prop_StreetSign_06` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_StreetSign_06.fbx` |
| Town | `SM_Prop_StreetSign_Arrow_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_StreetSign_Arrow_01.fbx` |
| Town | `SM_Prop_StreetSign_Pole_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_StreetSign_Pole_01.fbx` |
| Town | `SM_Prop_Streetlamp_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Streetlamp_01.fbx` |
| Town | `SM_Prop_Streetlamp_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Streetlamp_02.fbx` |
| Town | `SM_Prop_Television_DVD_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Television_DVD_01.fbx` |
| Town | `SM_Prop_Television_Flat_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Television_Flat_01.fbx` |
| Town | `SM_Prop_Television_Flat_Wall_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Television_Flat_Wall_01.fbx` |
| Town | `SM_Prop_Television_Old_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Television_Old_01.fbx` |
| Town | `SM_Prop_Television_Remote_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Television_Remote_01.fbx` |
| Town | `SM_Prop_Television_Remote_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Television_Remote_02.fbx` |
| Town | `SM_Prop_Toaster_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toaster_01.fbx` |
| Town | `SM_Prop_ToiletBrush_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToiletBrush_01.fbx` |
| Town | `SM_Prop_Toilet_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toilet_01.fbx` |
| Town | `SM_Prop_Toilet_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Toilet_02.fbx` |
| Town | `SM_Prop_ToolBoard_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToolBoard_01.fbx` |
| Town | `SM_Prop_ToolBoard_01_Combined` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToolBoard_01_Combined.fbx` |
| Town | `SM_Prop_ToolCabinet_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToolCabinet_01.fbx` |
| Town | `SM_Prop_TowelRack_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_TowelRack_01.fbx` |
| Town | `SM_Prop_TowelRack_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_TowelRack_02.fbx` |
| Town | `SM_Prop_ToyBlock_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToyBlock_01.fbx` |
| Town | `SM_Prop_ToyBlock_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToyBlock_02.fbx` |
| Town | `SM_Prop_ToyBlock_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToyBlock_03.fbx` |
| Town | `SM_Prop_ToyTrain_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_ToyTrain_01.fbx` |
| Town | `SM_Prop_Trampoline_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Trampoline_01.fbx` |
| Town | `SM_Prop_VendingMachine_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_VendingMachine_01.fbx` |
| Town | `SM_Prop_WallLight_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WallLight_01.fbx` |
| Town | `SM_Prop_WashingLine_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WashingLine_01.fbx` |
| Town | `SM_Prop_WashingLine_02` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WashingLine_02.fbx` |
| Town | `SM_Prop_WashingLine_03` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WashingLine_03.fbx` |
| Town | `SM_Prop_WashingLine_04` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WashingLine_04.fbx` |
| Town | `SM_Prop_WashingLine_05` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WashingLine_05.fbx` |
| Town | `SM_Prop_Wheelbarrow_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Wheelbarrow_01.fbx` |
| Town | `SM_Prop_WorkShelf_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WorkShelf_01.fbx` |
| Town | `SM_Prop_WorkShelf_01_Combined` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_WorkShelf_01_Combined.fbx` |
| Town | `SM_Prop_Workbench_01` | Prop: furnish houses and offices, break or carry it | `FBX/SM_Prop_Workbench_01.fbx` |
| Town | `SM_Veh_Bus_01` | Cars on the street (scenery; later something to crush) | `FBX/SM_Veh_Bus_01.fbx` |
| Town | `SM_Veh_Convertable_01` | Cars on the street (scenery; later something to crush) | `FBX/SM_Veh_Convertable_01.fbx` |
| Town | `SM_Veh_Firetruck_01` | Cars on the street (scenery; later something to crush) | `FBX/SM_Veh_Firetruck_01.fbx` |
| Town | `SM_Veh_Pickup_01` | Cars on the street (scenery; later something to crush) | `FBX/SM_Veh_Pickup_01.fbx` |
| Town | `SM_Veh_SchoolBus_01` | Cars on the street (scenery; later something to crush) | `FBX/SM_Veh_SchoolBus_01.fbx` |
| Town | `SM_Veh_Truck_01` | Cars on the street (scenery; later something to crush) | `FBX/SM_Veh_Truck_01.fbx` |
