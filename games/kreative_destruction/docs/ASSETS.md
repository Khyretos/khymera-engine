# Kreative Destruction: assets
Made by `tools/make_asset_list.py` (edit its ROLES table, not this file). Every model of Synty **POLYGON_Construction** (683 models) is registered here, so the game can use any of them by name: `models.load("POLYGON_Construction/SM_Prop_Skip_01")` or `shared.assets.find("skip")` (`scripts/00_assets.lua`). The pack lives on Kees's PC under `assets/synty/POLYGON_Construction` and is never in git; the models the game actually uses are copied into this game's `assets/` by `tools/project/gather_assets.py` (`assets/MANIFEST.md`).

Other packs: none yet. Sounds come from Kees's own sound library (`assets/sounds/sound_events.yaml`): wood, brick and metal hits, the coin for a payout. Animations: UAL (Universal Animation Library) clips the template already uses, plus a two-handed swing for the sledgehammer (docs/DECISIONS.md D-09).

| When | Models |
|---|---|
| MVP: the first playable version | 51 |
| P2: more tools, buffs, house parts | 40 |
| P3: saws, trailer, skip truck | 25 |
| P4: concrete, breakers, first vehicle | 48 |
| P5: big machines, wrecking ball, C4 | 27 |
| P6: profiles, co-op looks | 37 |
| Registered, no part yet (usable by name any time) | 455 |


## MVP: the first playable version

| Model | Part in the game | File in the pack |
|---|---|---|
| `SK_Chr_Inspector_Male_01` | The foreman (tutorial), with the clipboard | `FBX/Chr/SK_Chr_Inspector_Male_01.fbx` |
| `SK_Veh_Pickup_01` | Your van/ute, parked by the base (driving it: later) | `FBX/SK_Veh_Pickup_01.fbx` |
| `SK_Veh_Pickup_01_Canopy` | The ute's canopy and toolbox | `FBX/SK_Veh_Pickup_01_Canopy.fbx` |
| `SK_Veh_Pickup_01_ToolBox` | The ute's canopy and toolbox | `FBX/SK_Veh_Pickup_01_ToolBox.fbx` |
| `SM_Bld_Portable_Office_01` | The base: the portable office with the computer (shop) | `FBX/SM_Bld_Portable_Office_01.fbx` |
| `SM_Bld_Portable_Office_Door_01` | The base's door | `FBX/SM_Bld_Portable_Office_Door_01.fbx` |
| `SM_Bld_Portable_Office_Glass_01` | The base's windows | `FBX/SM_Bld_Portable_Office_Glass_01.fbx` |
| `SM_Item_Clipboard_01` | The foreman's clipboard (in his hand) | `FBX/SM_Item_Clipboard_01.fbx` |
| `SM_Prop_Barrier_01` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_01.fbx` |
| `SM_Prop_Barrier_Long_01` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_Long_01.fbx` |
| `SM_Prop_Barrier_Long_02_Tarp` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_Long_02_Tarp.fbx` |
| `SM_Prop_Barrier_Plastic_01` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_Plastic_01.fbx` |
| `SM_Prop_Barrier_Plastic_02` | Barriers at the site entrance | `FBX/SM_Prop_Barrier_Plastic_02.fbx` |
| `SM_Prop_Chair_Folding_01` | Chair in the base | `FBX/SM_Prop_Chair_Folding_01.fbx` |
| `SM_Prop_Cone_01` | Traffic cones at the kerb | `FBX/SM_Prop_Cone_01.fbx` |
| `SM_Prop_Cone_02` | Traffic cones at the kerb | `FBX/SM_Prop_Cone_02.fbx` |
| `SM_Prop_Cone_Barrier_01` | Traffic cones at the kerb | `FBX/SM_Prop_Cone_Barrier_01.fbx` |
| `SM_Prop_Fence_Wire_01` | Site fence round the plot | `FBX/SM_Prop_Fence_Wire_01.fbx` |
| `SM_Prop_Floodlights_01` | Floodlights by the base | `FBX/SM_Prop_Floodlights_01.fbx` |
| `SM_Prop_Pallet_01` | Pallets lying on the site | `FBX/SM_Prop_Pallet_01.fbx` |
| `SM_Prop_Pallet_02` | Pallets lying on the site | `FBX/SM_Prop_Pallet_02.fbx` |
| `SM_Prop_Pallet_03` | Pallets lying on the site | `FBX/SM_Prop_Pallet_03.fbx` |
| `SM_Prop_Plank_Stack_01` | Stack of planks by the base | `FBX/SM_Prop_Plank_Stack_01.fbx` |
| `SM_Prop_Plank_Stack_02` | Stack of planks by the base | `FBX/SM_Prop_Plank_Stack_02.fbx` |
| `SM_Prop_Plans_01` | House plans on the base's table: the job sheet (what the house is made of) | `FBX/SM_Prop_Plans_01.fbx` |
| `SM_Prop_Portaloo_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_01.fbx` |
| `SM_Prop_Portaloo_01_Door` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_01_Door.fbx` |
| `SM_Prop_Portaloo_Temp_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_Temp_01.fbx` |
| `SM_Prop_Portaloo_Temp_Bucket_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_Temp_Bucket_01.fbx` |
| `SM_Prop_Portaloo_Temp_Bucket_Lid_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_Temp_Bucket_Lid_01.fbx` |
| `SM_Prop_Portaloo_Temp_Door_01` | Portaloo on the site (a goofy place to knock a friend into) | `FBX/SM_Prop_Portaloo_Temp_Door_01.fbx` |
| `SM_Prop_Sign_01` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_01.fbx` |
| `SM_Prop_Sign_02` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_02.fbx` |
| `SM_Prop_Sign_03` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_03.fbx` |
| `SM_Prop_Sign_04` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_04.fbx` |
| `SM_Prop_Sign_05` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_05.fbx` |
| `SM_Prop_Sign_06` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_06.fbx` |
| `SM_Prop_Sign_07` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_07.fbx` |
| `SM_Prop_Sign_08` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_08.fbx` |
| `SM_Prop_Sign_09` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_09.fbx` |
| `SM_Prop_Sign_10` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_10.fbx` |
| `SM_Prop_Sign_11` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_11.fbx` |
| `SM_Prop_Sign_Road_01` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_Road_01.fbx` |
| `SM_Prop_Sign_Road_02` | Site signs ('Hard hat area') | `FBX/SM_Prop_Sign_Road_02.fbx` |
| `SM_Prop_Skip_01` | The skip: drop pieces in to get paid | `FBX/SM_Prop_Skip_01.fbx` |
| `SM_Prop_Table_01` | Table in the base under the computer | `FBX/SM_Prop_Table_01.fbx` |
| `SM_Prop_Wheelbarrow_01` | Wheelbarrow: standing there in the MVP, a cart you push in P2 | `FBX/SM_Prop_Wheelbarrow_01.fbx` |
| `SM_Prop_Wheelbarrow_Wheel_01` | Wheelbarrow: standing there in the MVP, a cart you push in P2 | `FBX/SM_Prop_Wheelbarrow_Wheel_01.fbx` |
| `SM_Tool_Hammer_Claw` | Tool: claw hammer, the one you start with (power 1) | `FBX/SM_Tool_Hammer_Claw.fbx` |
| `SM_Tool_Hammer_Sledge` | Tool: sledgehammer, the first thing you buy ($150, power 4) | `FBX/SM_Tool_Hammer_Sledge.fbx` |
| `SM_Veh_Pickup_Light_01` | The ute's light bar | `FBX/SM_Veh_Pickup_Light_01.fbx` |

## P2: more tools, buffs, house parts

| Model | Part in the game | File in the pack |
|---|---|---|
| `SM_Bld_House_Ceiling_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Ceiling_01.fbx` |
| `SM_Bld_House_Ceiling_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Ceiling_02.fbx` |
| `SM_Bld_House_Corner_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Corner_01.fbx` |
| `SM_Bld_House_Corner_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Corner_02.fbx` |
| `SM_Bld_House_Roof_Beam_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Roof_Beam_01.fbx` |
| `SM_Bld_House_Truss_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Truss_01.fbx` |
| `SM_Bld_House_Truss_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Truss_02.fbx` |
| `SM_Bld_House_Wall_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_01.fbx` |
| `SM_Bld_House_Wall_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_02.fbx` |
| `SM_Bld_House_Wall_03` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_03.fbx` |
| `SM_Bld_House_Wall_04` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_04.fbx` |
| `SM_Bld_House_Wall_Door_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Door_01.fbx` |
| `SM_Bld_House_Wall_Door_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Door_02.fbx` |
| `SM_Bld_House_Wall_Door_03` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Door_03.fbx` |
| `SM_Bld_House_Wall_Door_04` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Door_04.fbx` |
| `SM_Bld_House_Wall_Window_01` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Window_01.fbx` |
| `SM_Bld_House_Wall_Window_02` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Window_02.fbx` |
| `SM_Bld_House_Wall_Window_03` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Window_03.fbx` |
| `SM_Bld_House_Wall_Window_04` | House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2 | `FBX/SM_Bld_House_Wall_Window_04.fbx` |
| `SM_Chr_Attach_Helmet_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_01.fbx` |
| `SM_Chr_Attach_Helmet_02` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_02.fbx` |
| `SM_Chr_Attach_Helmet_Backwards_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Backwards_01.fbx` |
| `SM_Chr_Attach_Helmet_Earmuffs_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Earmuffs_01.fbx` |
| `SM_Chr_Attach_Helmet_Earmuffs_02` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Earmuffs_02.fbx` |
| `SM_Chr_Attach_Helmet_Goggles_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Goggles_01.fbx` |
| `SM_Chr_Attach_Helmet_Hat_01` | Hard hat on the player: 'don't forget your helmet' | `FBX/SM_Chr_Attach_Helmet_Hat_01.fbx` |
| `SM_Item_Alcohol_01` | Buff: the stamina drink Kees named (alcohol); open question Q1 | `FBX/SM_Item_Alcohol_01.fbx` |
| `SM_Item_Alcohol_02` | Buff: the stamina drink Kees named (alcohol); open question Q1 | `FBX/SM_Item_Alcohol_02.fbx` |
| `SM_Item_Alcohol_03` | Buff: the stamina drink Kees named (alcohol); open question Q1 | `FBX/SM_Item_Alcohol_03.fbx` |
| `SM_Item_Flask_Mug_01` | Buff: coffee, more speed for a while (VN46) | `FBX/SM_Item_Flask_Mug_01.fbx` |
| `SM_Item_Hammer_Claw` | World copies of the hammers: a hammer lying in the van to pick up | `FBX/SM_Item_Hammer_Claw.fbx` |
| `SM_Item_Hammer_Mallet` | World copies of the hammers: a hammer lying in the van to pick up | `FBX/SM_Item_Hammer_Mallet.fbx` |
| `SM_Item_Hammer_Sledge` | World copies of the hammers: a hammer lying in the van to pick up | `FBX/SM_Item_Hammer_Sledge.fbx` |
| `SM_Item_Radio_01` | Radio in the base: the game's music comes from it | `FBX/SM_Item_Radio_01.fbx` |
| `SM_Prop_Drink_Dispenser_01` | Water cooler in the base (rest: stamina back faster) | `FBX/SM_Prop_Drink_Dispenser_01.fbx` |
| `SM_Prop_Radio_01` | Site radio (music, the foreman's jokes) | `FBX/SM_Prop_Radio_01.fbx` |
| `SM_Prop_Skip_Large_01` | The big skip (an upgrade: holds more before it must be emptied) | `FBX/SM_Prop_Skip_Large_01.fbx` |
| `SM_Tool_Crowbar_01` | Tool: crowbar, prise planks and boards off whole (pay more) | `FBX/SM_Tool_Crowbar_01.fbx` |
| `SM_Tool_Hammer_Mallet` | Tool: mallet ($60, power 2, fast swings) | `FBX/SM_Tool_Hammer_Mallet.fbx` |
| `SM_Tool_Prybar_01` | Tool: pry bar, as the crowbar, smaller | `FBX/SM_Tool_Prybar_01.fbx` |

## P3: saws, trailer, skip truck

| Model | Part in the game | File in the pack |
|---|---|---|
| `SK_Veh_Trailer_01` | Trailer: tow the base to the next house (VN46 relocate the base) | `FBX/SK_Veh_Trailer_01.fbx` |
| `SK_Veh_Trailer_02` | Trailer: tow the base to the next house (VN46 relocate the base) | `FBX/SK_Veh_Trailer_02.fbx` |
| `SK_Veh_Truck_01` | The truck itself (cab and chassis) | `FBX/SK_Veh_Truck_01.fbx` |
| `SK_Veh_Truck_01_DumpTray_01` | Dump truck trays: loose rubble to the tip | `FBX/SK_Veh_Truck_01_DumpTray_01.fbx` |
| `SK_Veh_Truck_01_DumpTray_02` | Dump truck trays: loose rubble to the tip | `FBX/SK_Veh_Truck_01_DumpTray_02.fbx` |
| `SK_Veh_Truck_01_DumpsterTray` | The skip truck: carry a full skip to the tip (VN44) | `FBX/SK_Veh_Truck_01_DumpsterTray.fbx` |
| `SM_Prop_HandTrolley_01` | Hand trolley: carry two heavy pieces at once | `FBX/SM_Prop_HandTrolley_01.fbx` |
| `SM_Prop_HandTrolley_Wheel_01` | Hand trolley: carry two heavy pieces at once | `FBX/SM_Prop_HandTrolley_Wheel_01.fbx` |
| `SM_Prop_HandTrolley_Wheel_02` | Hand trolley: carry two heavy pieces at once | `FBX/SM_Prop_HandTrolley_Wheel_02.fbx` |
| `SM_Tool_Angle_Grinder_01` | Tool: angle grinder, cuts steel and rebar (sparks) | `FBX/SM_Tool_Angle_Grinder_01.fbx` |
| `SM_Tool_Angle_Grinder_01_Battery` | Tool: angle grinder, cuts steel and rebar (sparks) | `FBX/SM_Tool_Angle_Grinder_01_Battery.fbx` |
| `SM_Tool_Angle_Grinder_01_Disk` | Tool: angle grinder, cuts steel and rebar (sparks) | `FBX/SM_Tool_Angle_Grinder_01_Disk.fbx` |
| `SM_Tool_Angle_Grinder_01_Trigger` | Tool: angle grinder, cuts steel and rebar (sparks) | `FBX/SM_Tool_Angle_Grinder_01_Trigger.fbx` |
| `SM_Tool_Circular_Saw_01` | Tool: circular saw, faster cuts (body, battery, blade, trigger) | `FBX/SM_Tool_Circular_Saw_01.fbx` |
| `SM_Tool_Circular_Saw_01_Battery` | Tool: circular saw, faster cuts (body, battery, blade, trigger) | `FBX/SM_Tool_Circular_Saw_01_Battery.fbx` |
| `SM_Tool_Circular_Saw_01_Blade` | Tool: circular saw, faster cuts (body, battery, blade, trigger) | `FBX/SM_Tool_Circular_Saw_01_Blade.fbx` |
| `SM_Tool_Circular_Saw_01_Trigger` | Tool: circular saw, faster cuts (body, battery, blade, trigger) | `FBX/SM_Tool_Circular_Saw_01_Trigger.fbx` |
| `SM_Tool_Handsaw_01` | Tool: handsaw, cut beams and plywood (needs engine cut E3) | `FBX/SM_Tool_Handsaw_01.fbx` |
| `SM_Tool_Handsaw_02` | Tool: handsaw, cut beams and plywood (needs engine cut E3) | `FBX/SM_Tool_Handsaw_02.fbx` |
| `SM_Tool_Saber_Saw_01` | Tool: saber saw, cuts beams in place | `FBX/SM_Tool_Saber_Saw_01.fbx` |
| `SM_Tool_Saber_Saw_01_Battery` | Tool: saber saw, cuts beams in place | `FBX/SM_Tool_Saber_Saw_01_Battery.fbx` |
| `SM_Tool_Saber_Saw_01_Blade` | Tool: saber saw, cuts beams in place | `FBX/SM_Tool_Saber_Saw_01_Blade.fbx` |
| `SM_Tool_Saber_Saw_01_Trigger` | Tool: saber saw, cuts beams in place | `FBX/SM_Tool_Saber_Saw_01_Trigger.fbx` |
| `SM_Veh_Truck_01_DumpTray_01_Dirt_01` | Dirt load in the dump tray | `FBX/SM_Veh_Truck_01_DumpTray_01_Dirt_01.fbx` |
| `SM_Veh_Truck_01_DumpTray_02_Dirt_01` | Dirt load in the dump tray | `FBX/SM_Veh_Truck_01_DumpTray_02_Dirt_01.fbx` |

## P4: concrete, breakers, first vehicle

| Model | Part in the game | File in the pack |
|---|---|---|
| `SK_Veh_Mini_Loader_01` | Mini loader (bobcat): the first vehicle you can buy | `FBX/SK_Veh_Mini_Loader_01.fbx` |
| `SK_Veh_Mini_Loader_02` | Mini loader (bobcat): the first vehicle you can buy | `FBX/SK_Veh_Mini_Loader_02.fbx` |
| `SM_Bld_ConcreteFrame_Pillar_01` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_01.fbx` |
| `SM_Bld_ConcreteFrame_Pillar_02` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_02.fbx` |
| `SM_Bld_ConcreteFrame_Pillar_03` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_03.fbx` |
| `SM_Bld_ConcreteFrame_Pillar_Short_01` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_Short_01.fbx` |
| `SM_Bld_ConcreteFrame_Pillar_Short_02` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_Short_02.fbx` |
| `SM_Bld_ConcreteFrame_Pillar_Short_03` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Pillar_Short_03.fbx` |
| `SM_Bld_ConcreteFrame_Wall_01` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Wall_01.fbx` |
| `SM_Bld_ConcreteFrame_Wall_02` | Concrete frame buildings (big jobs) | `FBX/SM_Bld_ConcreteFrame_Wall_02.fbx` |
| `SM_Bld_ConcreteRebar_Pillar_01` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_01.fbx` |
| `SM_Bld_ConcreteRebar_Pillar_02` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_02.fbx` |
| `SM_Bld_ConcreteRebar_Pillar_03` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_03.fbx` |
| `SM_Bld_ConcreteRebar_Pillar_Short_01` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_Short_01.fbx` |
| `SM_Bld_ConcreteRebar_Pillar_Short_02` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_Short_02.fbx` |
| `SM_Bld_ConcreteRebar_Pillar_Short_03` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Pillar_Short_03.fbx` |
| `SM_Bld_ConcreteRebar_Wall_01` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_01.fbx` |
| `SM_Bld_ConcreteRebar_Wall_02` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_02.fbx` |
| `SM_Bld_ConcreteRebar_Wall_03` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_03.fbx` |
| `SM_Bld_ConcreteRebar_Wall_04` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_04.fbx` |
| `SM_Bld_ConcreteRebar_Wall_05` | Concrete with rebar showing (half-broken look, steel to cut) | `FBX/SM_Bld_ConcreteRebar_Wall_05.fbx` |
| `SM_Bld_Concrete_Floor_01` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Floor_01.fbx` |
| `SM_Bld_Concrete_Floor_02` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Floor_02.fbx` |
| `SM_Bld_Concrete_Floor_03` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Floor_03.fbx` |
| `SM_Bld_Concrete_Floor_04` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Floor_04.fbx` |
| `SM_Bld_Concrete_Pillar_01` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_01.fbx` |
| `SM_Bld_Concrete_Pillar_02` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_02.fbx` |
| `SM_Bld_Concrete_Pillar_03` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_03.fbx` |
| `SM_Bld_Concrete_Pillar_Short_01` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_Short_01.fbx` |
| `SM_Bld_Concrete_Pillar_Short_02` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_Short_02.fbx` |
| `SM_Bld_Concrete_Pillar_Short_03` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Pillar_Short_03.fbx` |
| `SM_Bld_Concrete_Slab_04` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Slab_04.fbx` |
| `SM_Bld_Concrete_Wall_01` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Wall_01.fbx` |
| `SM_Bld_Concrete_Wall_02` | Concrete floors, slabs, pillars, walls (big jobs, foundations) | `FBX/SM_Bld_Concrete_Wall_02.fbx` |
| `SM_Prop_Rubble_Concrete_01` | Rubble piles (scenery; small pieces of concrete look) | `FBX/SM_Prop_Rubble_Concrete_01.fbx` |
| `SM_Prop_Rubble_Concrete_02` | Rubble piles (scenery; small pieces of concrete look) | `FBX/SM_Prop_Rubble_Concrete_02.fbx` |
| `SM_Prop_Rubble_Concrete_03` | Rubble piles (scenery; small pieces of concrete look) | `FBX/SM_Prop_Rubble_Concrete_03.fbx` |
| `SM_Tool_Concrete_Breaker_Hand_01` | Tool: hand breaker, floors and walls, some recoil | `FBX/SM_Tool_Concrete_Breaker_Hand_01.fbx` |
| `SM_Tool_Concrete_Breaker_Hand_01_Battery` | Tool: hand breaker, floors and walls, some recoil | `FBX/SM_Tool_Concrete_Breaker_Hand_01_Battery.fbx` |
| `SM_Tool_Concrete_Breaker_Hand_01_Bit` | Tool: hand breaker, floors and walls, some recoil | `FBX/SM_Tool_Concrete_Breaker_Hand_01_Bit.fbx` |
| `SM_Tool_Concrete_Breaker_Hand_01_Trigger` | Tool: hand breaker, floors and walls, some recoil | `FBX/SM_Tool_Concrete_Breaker_Hand_01_Trigger.fbx` |
| `SM_Tool_Concrete_Breaker_Jackhammer_01` | Tool: jackhammer, foundations and vaults, strong recoil to hold steady | `FBX/SM_Tool_Concrete_Breaker_Jackhammer_01.fbx` |
| `SM_Tool_Concrete_Breaker_Jackhammer_01_Bit` | Tool: jackhammer, foundations and vaults, strong recoil to hold steady | `FBX/SM_Tool_Concrete_Breaker_Jackhammer_01_Bit.fbx` |
| `SM_Tool_Concrete_Saw_01` | Tool: concrete saw, cuts slabs into pieces you can carry | `FBX/SM_Tool_Concrete_Saw_01.fbx` |
| `SM_Tool_Concrete_Saw_01_Blade` | Tool: concrete saw, cuts slabs into pieces you can carry | `FBX/SM_Tool_Concrete_Saw_01_Blade.fbx` |
| `SM_Tool_Torch_01` | Tool: torch (flashlight) for dark rooms and vaults | `FBX/SM_Tool_Torch_01.fbx` |
| `SM_Tool_Torch_01_Battery` | Tool: torch (flashlight) for dark rooms and vaults | `FBX/SM_Tool_Torch_01_Battery.fbx` |
| `SM_Tool_Torch_01_Triger` | Tool: torch (flashlight) for dark rooms and vaults | `FBX/SM_Tool_Torch_01_Triger.fbx` |

## P5: big machines, wrecking ball, C4

| Model | Part in the game | File in the pack |
|---|---|---|
| `SK_Veh_Crane_01` | Crane and wrecking balls: drive the wrecking ball (VN44) | `FBX/SK_Veh_Crane_01.fbx` |
| `SK_Veh_Crane_01_WreckingBall_01` | Crane and wrecking balls: drive the wrecking ball (VN44) | `FBX/SK_Veh_Crane_01_WreckingBall_01.fbx` |
| `SK_Veh_Crane_01_WreckingBall_02` | Crane and wrecking balls: drive the wrecking ball (VN44) | `FBX/SK_Veh_Crane_01_WreckingBall_02.fbx` |
| `SK_Veh_Excavator_01` | Excavators: dig foundations, knock walls | `FBX/SK_Veh_Excavator_01.fbx` |
| `SK_Veh_Excavator_02` | Excavators: dig foundations, knock walls | `FBX/SK_Veh_Excavator_02.fbx` |
| `SK_Veh_Excavator_02_Auger_01` | Excavators: dig foundations, knock walls | `FBX/SK_Veh_Excavator_02_Auger_01.fbx` |
| `SK_Veh_Excavator_02_Breaker_01` | Excavator breaker arm | `FBX/SK_Veh_Excavator_02_Breaker_01.fbx` |
| `SK_Veh_Loader_01` | Loader: scoop rubble into the truck | `FBX/SK_Veh_Loader_01.fbx` |
| `SM_Bld_Crane_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_01.fbx` |
| `SM_Bld_Crane_Hook_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Hook_01.fbx` |
| `SM_Bld_Crane_Hook_Beams_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Hook_Beams_01.fbx` |
| `SM_Bld_Crane_Hook_Container_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Hook_Container_01.fbx` |
| `SM_Bld_Crane_Hook_Wire_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Hook_Wire_01.fbx` |
| `SM_Bld_Crane_Section_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Section_01.fbx` |
| `SM_Bld_Crane_Slide_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Slide_01.fbx` |
| `SM_Bld_Crane_Top_01` | Tower crane parts: the big site, the wrecking ball crane | `FBX/SM_Bld_Crane_Top_01.fbx` |
| `SM_Item_WalkieTalkie_01` | C4 detonator later (the destruction demo uses it the same way) | `FBX/SM_Item_WalkieTalkie_01.fbx` |
| `SM_Tool_Drill_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_01.fbx` |
| `SM_Tool_Drill_Battery_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_Battery_01.fbx` |
| `SM_Tool_Drill_Bit_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_Bit_01.fbx` |
| `SM_Tool_Drill_Chuck_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_Chuck_01.fbx` |
| `SM_Tool_Drill_Trigger_01` | Tool: drill, holes for C4 later; prop on the shop shelf before | `FBX/SM_Tool_Drill_Trigger_01.fbx` |
| `SM_Veh_Bulldozer_01` | Bulldozer: push rubble | `FBX/SM_Veh_Bulldozer_01.fbx` |
| `SM_Veh_Excavator_01_Bucket_02` | Excavator buckets | `FBX/SM_Veh_Excavator_01_Bucket_02.fbx` |
| `SM_Veh_Excavator_02_Bucket_01` | Excavator buckets | `FBX/SM_Veh_Excavator_02_Bucket_01.fbx` |
| `SM_Veh_Excavator_02_Bucket_02` | Excavator buckets | `FBX/SM_Veh_Excavator_02_Bucket_02.fbx` |
| `SM_Veh_Loader_01_Bucket` | Loader bucket | `FBX/SM_Veh_Loader_01_Bucket.fbx` |

## P6: profiles, co-op looks

| Model | Part in the game | File in the pack |
|---|---|---|
| `SK_Chr_Builder_Female_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Female_01.fbx` |
| `SK_Chr_Builder_Harness_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Harness_01.fbx` |
| `SK_Chr_Builder_HighVis_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_HighVis_01.fbx` |
| `SK_Chr_Builder_Male_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Male_01.fbx` |
| `SK_Chr_Builder_Overalls_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Overalls_01.fbx` |
| `SK_Chr_Builder_Raincoat_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Raincoat_01.fbx` |
| `SK_Chr_Builder_Singlet_01` | Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer) | `FBX/Chr/SK_Chr_Builder_Singlet_01.fbx` |
| `SK_Chr_Inspector_Female_01` | Second foreman / job inspector | `FBX/Chr/SK_Chr_Inspector_Female_01.fbx` |
| `SM_Chr_Attach_Beard_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_01.fbx` |
| `SM_Chr_Attach_Beard_02` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_02.fbx` |
| `SM_Chr_Attach_Beard_03` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_03.fbx` |
| `SM_Chr_Attach_Beard_Grey_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_Grey_01.fbx` |
| `SM_Chr_Attach_Beard_Grey_02` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Beard_Grey_02.fbx` |
| `SM_Chr_Attach_BeltLoop_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_BeltLoop_01.fbx` |
| `SM_Chr_Attach_BeltLoop_Chisel_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_BeltLoop_Chisel_01.fbx` |
| `SM_Chr_Attach_BeltLoop_Hammer_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_BeltLoop_Hammer_01.fbx` |
| `SM_Chr_Attach_BeltLoop_Screwdriver_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_BeltLoop_Screwdriver_01.fbx` |
| `SM_Chr_Attach_Cigarette_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Cigarette_01.fbx` |
| `SM_Chr_Attach_Cigarette_02` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Cigarette_02.fbx` |
| `SM_Chr_Attach_Earmuffs_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Earmuffs_01.fbx` |
| `SM_Chr_Attach_FaceShield_Mesh_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FaceShield_Mesh_01.fbx` |
| `SM_Chr_Attach_FaceShield_Mesh_Screen_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FaceShield_Mesh_Screen_01.fbx` |
| `SM_Chr_Attach_FaceShield_Plastic_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FaceShield_Plastic_01.fbx` |
| `SM_Chr_Attach_FaceShield_Plastic_Glass_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FaceShield_Plastic_Glass_01.fbx` |
| `SM_Chr_Attach_FilterMask_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_FilterMask_01.fbx` |
| `SM_Chr_Attach_Goatee_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Goatee_01.fbx` |
| `SM_Chr_Attach_Goggles_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Goggles_01.fbx` |
| `SM_Chr_Attach_Goggles_OnHead_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Goggles_OnHead_01.fbx` |
| `SM_Chr_Attach_Hat_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Hat_01.fbx` |
| `SM_Chr_Attach_ID_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_ID_01.fbx` |
| `SM_Chr_Attach_Mustache_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Mustache_01.fbx` |
| `SM_Chr_Attach_Pouch_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Pouch_01.fbx` |
| `SM_Chr_Attach_Pouch_02` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_Pouch_02.fbx` |
| `SM_Chr_Attach_SafteyGlasses_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_SafteyGlasses_01.fbx` |
| `SM_Chr_Attach_SunGlasses_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_SunGlasses_01.fbx` |
| `SM_Chr_Attach_WelderMask_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_WelderMask_01.fbx` |
| `SM_Chr_Attach_WelderMask_Shield_01` | Character attachments (helmets, ear muffs, glasses...) for customisation | `FBX/SM_Chr_Attach_WelderMask_Shield_01.fbx` |

## Registered, no part yet (usable by name any time)

| Model | Part in the game | File in the pack |
|---|---|---|
| `SK_Veh_Cherry_Picker_01` | Other site vehicles (parked props first) | `FBX/SK_Veh_Cherry_Picker_01.fbx` |
| `SK_Veh_Roller_01` | Other site vehicles (parked props first) | `FBX/SK_Veh_Roller_01.fbx` |
| `SK_Veh_Telehandler_01` | Other site vehicles (parked props first) | `FBX/SK_Veh_Telehandler_01.fbx` |
| `SK_Veh_Truck_01_ConcreteMixer` | Other site vehicles (parked props first) | `FBX/SK_Veh_Truck_01_ConcreteMixer.fbx` |
| `SM_Bld_Portable_Office_02` | Second base look (when you can buy a bigger base) | `FBX/SM_Bld_Portable_Office_02.fbx` |
| `SM_Bld_Portable_Office_Door_02` | Second base look (when you can buy a bigger base) | `FBX/SM_Bld_Portable_Office_Door_02.fbx` |
| `SM_Bld_Portable_Office_Glass_02` | Second base look (when you can buy a bigger base) | `FBX/SM_Bld_Portable_Office_Glass_02.fbx` |
| `SM_Bld_Retainer_Wall_01_Short` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Short.fbx` |
| `SM_Bld_Retainer_Wall_01_Short_Angled` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Short_Angled.fbx` |
| `SM_Bld_Retainer_Wall_01_Short_Corner` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Short_Corner.fbx` |
| `SM_Bld_Retainer_Wall_01_Tall` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Tall.fbx` |
| `SM_Bld_Retainer_Wall_01_Tall_Angled` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Tall_Angled.fbx` |
| `SM_Bld_Retainer_Wall_01_Tall_Corner` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_01_Tall_Corner.fbx` |
| `SM_Bld_Retainer_Wall_02_Short` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Short.fbx` |
| `SM_Bld_Retainer_Wall_02_Short_Angled` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Short_Angled.fbx` |
| `SM_Bld_Retainer_Wall_02_Short_Corner` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Short_Corner.fbx` |
| `SM_Bld_Retainer_Wall_02_Tall` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Tall.fbx` |
| `SM_Bld_Retainer_Wall_02_Tall_Angled` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Tall_Angled.fbx` |
| `SM_Bld_Retainer_Wall_02_Tall_Corner` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_02_Tall_Corner.fbx` |
| `SM_Bld_Retainer_Wall_Stone_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_Stone_01.fbx` |
| `SM_Bld_Retainer_Wall_Stone_01_End_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_Stone_01_End_01.fbx` |
| `SM_Bld_Retainer_Wall_Stone_01_End_02` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_Retainer_Wall_Stone_01_End_02.fbx` |
| `SM_Bld_SmokeStack_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_SmokeStack_01.fbx` |
| `SM_Bld_WaterTank_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_WaterTank_01.fbx` |
| `SM_Bld_WaterTank_02` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_WaterTank_02.fbx` |
| `SM_Bld_WaterTank_03` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_WaterTank_03.fbx` |
| `SM_Bld_WaterTower_01` | Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets | `FBX/SM_Bld_WaterTower_01.fbx` |
| `SM_Env_Bone_Rib_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Bone_Rib_01.fbx` |
| `SM_Env_Bone_Ribcage_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Bone_Ribcage_01.fbx` |
| `SM_Env_Bone_Vertebrae_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Bone_Vertebrae_01.fbx` |
| `SM_Env_DirtRoad_Corner_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_DirtRoad_Corner_01.fbx` |
| `SM_Env_DirtRoad_Driveway_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_DirtRoad_Driveway_01.fbx` |
| `SM_Env_DirtRoad_End_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_DirtRoad_End_01.fbx` |
| `SM_Env_DirtRoad_Straight_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_DirtRoad_Straight_01.fbx` |
| `SM_Env_Dirt_Dust_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Dust_01.fbx` |
| `SM_Env_Dirt_Edge_Corner_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Corner_01.fbx` |
| `SM_Env_Dirt_Edge_Corner_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Corner_02.fbx` |
| `SM_Env_Dirt_Edge_Ramp_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Ramp_01.fbx` |
| `SM_Env_Dirt_Edge_Ramp_Road_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Ramp_Road_01.fbx` |
| `SM_Env_Dirt_Edge_Straight_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Edge_Straight_01.fbx` |
| `SM_Env_Dirt_Hole_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Hole_01.fbx` |
| `SM_Env_Dirt_Pile_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Pile_01.fbx` |
| `SM_Env_Dirt_Pile_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Pile_02.fbx` |
| `SM_Env_Dirt_Pile_03` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Pile_03.fbx` |
| `SM_Env_Dirt_Pile_04` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Pile_04.fbx` |
| `SM_Env_Dirt_Rock_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rock_01.fbx` |
| `SM_Env_Dirt_Rock_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rock_02.fbx` |
| `SM_Env_Dirt_Rock_03` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rock_03.fbx` |
| `SM_Env_Dirt_Rock_04` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rock_04.fbx` |
| `SM_Env_Dirt_Rocks_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rocks_01.fbx` |
| `SM_Env_Dirt_Rocks_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rocks_02.fbx` |
| `SM_Env_Dirt_Rocks_03` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rocks_03.fbx` |
| `SM_Env_Dirt_Rocks_04` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Rocks_04.fbx` |
| `SM_Env_Dirt_Round_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Round_01.fbx` |
| `SM_Env_Dirt_Round_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Round_02.fbx` |
| `SM_Env_Dirt_Slope_Corner_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Slope_Corner_01.fbx` |
| `SM_Env_Dirt_Slope_Straight_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Slope_Straight_01.fbx` |
| `SM_Env_Dirt_Square_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Square_01.fbx` |
| `SM_Env_Dirt_Square_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Dirt_Square_02.fbx` |
| `SM_Env_Sidewalk_Driveway_01` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Sidewalk_Driveway_01.fbx` |
| `SM_Env_Sidewalk_Driveway_02` | Ground, dirt piles, plants, trees round the site | `FBX/SM_Env_Sidewalk_Driveway_02.fbx` |
| `SM_Generic_CloudRing_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_CloudRing_01.fbx` |
| `SM_Generic_Cloud_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Cloud_01.fbx` |
| `SM_Generic_Cloud_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Cloud_02.fbx` |
| `SM_Generic_Cloud_03` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Cloud_03.fbx` |
| `SM_Generic_Cloud_04` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Cloud_04.fbx` |
| `SM_Generic_Grass_Patch_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Grass_Patch_01.fbx` |
| `SM_Generic_Grass_Patch_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Grass_Patch_02.fbx` |
| `SM_Generic_Grass_Patch_03` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Grass_Patch_03.fbx` |
| `SM_Generic_Ground_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Ground_01.fbx` |
| `SM_Generic_Ground_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Ground_02.fbx` |
| `SM_Generic_Ground_03` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Ground_03.fbx` |
| `SM_Generic_Small_Rocks_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Small_Rocks_01.fbx` |
| `SM_Generic_Small_Rocks_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Small_Rocks_02.fbx` |
| `SM_Generic_TreeDead_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_TreeDead_01.fbx` |
| `SM_Generic_TreeStump_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_TreeStump_01.fbx` |
| `SM_Generic_Tree_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Tree_01.fbx` |
| `SM_Generic_Tree_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Tree_02.fbx` |
| `SM_Generic_Tree_03` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Tree_03.fbx` |
| `SM_Generic_Tree_04` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Tree_04.fbx` |
| `SM_Generic_Water_Plane_01` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Water_Plane_01.fbx` |
| `SM_Generic_Water_Plane_02` | Generic pieces (ground tiles, sky), scenery | `FBX/SM_Generic_Water_Plane_02.fbx` |
| `SM_Item_Battery_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Battery_01.fbx` |
| `SM_Item_Battery_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Battery_02.fbx` |
| `SM_Item_Chisel_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Chisel_01.fbx` |
| `SM_Item_Crowbar_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Crowbar_01.fbx` |
| `SM_Item_Handsaw_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Handsaw_01.fbx` |
| `SM_Item_Handsaw_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Handsaw_02.fbx` |
| `SM_Item_Nail_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_01.fbx` |
| `SM_Item_Nail_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_02.fbx` |
| `SM_Item_Nail_03` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_03.fbx` |
| `SM_Item_Nail_04` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_04.fbx` |
| `SM_Item_Nail_05` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_05.fbx` |
| `SM_Item_Nail_06` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_06.fbx` |
| `SM_Item_Nail_07` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_07.fbx` |
| `SM_Item_Nail_08` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_08.fbx` |
| `SM_Item_Nail_09` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Nail_09.fbx` |
| `SM_Item_Paint_Brush_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Brush_01.fbx` |
| `SM_Item_Paint_Brush_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Brush_02.fbx` |
| `SM_Item_Paint_Roller_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Roller_01.fbx` |
| `SM_Item_Paint_Roller_01_Brush` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Roller_01_Brush.fbx` |
| `SM_Item_Paint_Roller_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Roller_02.fbx` |
| `SM_Item_Paint_Roller_02_Brush` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Paint_Roller_02_Brush.fbx` |
| `SM_Item_Pencil_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pencil_01.fbx` |
| `SM_Item_Pencil_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pencil_02.fbx` |
| `SM_Item_Pipe_Wrench_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pipe_Wrench_01.fbx` |
| `SM_Item_Pliers_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pliers_01.fbx` |
| `SM_Item_Pliers_01_1` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Pliers_01_1.fbx` |
| `SM_Item_Prybar_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Prybar_01.fbx` |
| `SM_Item_Screw_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_01.fbx` |
| `SM_Item_Screw_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_02.fbx` |
| `SM_Item_Screw_03` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_03.fbx` |
| `SM_Item_Screw_04` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_04.fbx` |
| `SM_Item_Screw_Driver_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Screw_Driver_01.fbx` |
| `SM_Item_Spirit_Level_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Spirit_Level_01.fbx` |
| `SM_Item_SprayCan_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_SprayCan_01.fbx` |
| `SM_Item_SprayCan_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_SprayCan_02.fbx` |
| `SM_Item_Square_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Square_01.fbx` |
| `SM_Item_Tape_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Tape_01.fbx` |
| `SM_Item_Tape_Measure_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Tape_Measure_01.fbx` |
| `SM_Item_Tape_Measure_01_Tape` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Tape_Measure_01_Tape.fbx` |
| `SM_Item_ToiletRoll_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_ToiletRoll_01.fbx` |
| `SM_Item_Trowel_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Trowel_01.fbx` |
| `SM_Item_Trowel_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Trowel_02.fbx` |
| `SM_Item_Wrench_01` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Wrench_01.fbx` |
| `SM_Item_Wrench_02` | Small items: shop shelf, van interior, things lying in houses | `FBX/SM_Item_Wrench_02.fbx` |
| `SM_Prop_Anvil_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Anvil_01.fbx` |
| `SM_Prop_BarrelStack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_BarrelStack_01.fbx` |
| `SM_Prop_BarrelStack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_BarrelStack_02.fbx` |
| `SM_Prop_BarrelStack_03_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_BarrelStack_03_Tarp.fbx` |
| `SM_Prop_Barrel_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_01.fbx` |
| `SM_Prop_Barrel_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_02.fbx` |
| `SM_Prop_Barrel_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_03.fbx` |
| `SM_Prop_Barrel_Coloured_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Coloured_01.fbx` |
| `SM_Prop_Barrel_Oil_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Oil_01.fbx` |
| `SM_Prop_Barrel_Oil_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Oil_01_Handle.fbx` |
| `SM_Prop_Barrel_Oil_01_Pump` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Oil_01_Pump.fbx` |
| `SM_Prop_Barrel_Trash_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Trash_01.fbx` |
| `SM_Prop_Barrel_Water_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barrel_Water_01.fbx` |
| `SM_Prop_Barricade_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barricade_01.fbx` |
| `SM_Prop_Barricade_Concrete_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Barricade_Concrete_01.fbx` |
| `SM_Prop_Battery_Charger_Dual_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Dual_01.fbx` |
| `SM_Prop_Battery_Charger_Dual_01_1` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Dual_01_1.fbx` |
| `SM_Prop_Battery_Charger_Dual_01_2` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Dual_01_2.fbx` |
| `SM_Prop_Battery_Charger_Single_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Single_01.fbx` |
| `SM_Prop_Battery_Charger_Single_01_Battery` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Battery_Charger_Single_01_Battery.fbx` |
| `SM_Prop_Beam_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Beam_01.fbx` |
| `SM_Prop_Beam_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Beam_Stack_01.fbx` |
| `SM_Prop_Brick_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_01.fbx` |
| `SM_Prop_Brick_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_02.fbx` |
| `SM_Prop_Brick_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_03.fbx` |
| `SM_Prop_Brick_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_Stack_01.fbx` |
| `SM_Prop_Brick_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_Stack_02.fbx` |
| `SM_Prop_Brick_Stack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_Stack_03.fbx` |
| `SM_Prop_Brick_Stack_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Brick_Stack_04.fbx` |
| `SM_Prop_CarBattery_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CarBattery_01.fbx` |
| `SM_Prop_CardboardBox_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_01.fbx` |
| `SM_Prop_CardboardBox_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_02.fbx` |
| `SM_Prop_CardboardBox_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_03.fbx` |
| `SM_Prop_CardboardBox_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_04.fbx` |
| `SM_Prop_CardboardBox_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_05.fbx` |
| `SM_Prop_CardboardBox_06` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_06.fbx` |
| `SM_Prop_CardboardBox_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_Stack_01.fbx` |
| `SM_Prop_CardboardBox_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_Stack_02.fbx` |
| `SM_Prop_CardboardBox_Stack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_Stack_03.fbx` |
| `SM_Prop_CardboardBox_Stack_03_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_CardboardBox_Stack_03_Tarp.fbx` |
| `SM_Prop_Chair_Metal_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Chair_Metal_01.fbx` |
| `SM_Prop_Chair_Plastic_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Chair_Plastic_01.fbx` |
| `SM_Prop_Cinderblock_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Cinderblock_01.fbx` |
| `SM_Prop_Compactor_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Compactor_01.fbx` |
| `SM_Prop_Compactor_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Compactor_02.fbx` |
| `SM_Prop_Compressor_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Compressor_01.fbx` |
| `SM_Prop_ConcreteBag_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ConcreteBag_01.fbx` |
| `SM_Prop_ConcreteBag_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ConcreteBag_Stack_01.fbx` |
| `SM_Prop_ConcreteBag_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ConcreteBag_Stack_02.fbx` |
| `SM_Prop_ConcreteBag_Stack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ConcreteBag_Stack_03.fbx` |
| `SM_Prop_Concrete_Mixer_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Mixer_01.fbx` |
| `SM_Prop_Concrete_Mixer_01_Bowl` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Mixer_01_Bowl.fbx` |
| `SM_Prop_Concrete_Mixer_01_Wheel` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Mixer_01_Wheel.fbx` |
| `SM_Prop_Concrete_Slab_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_01.fbx` |
| `SM_Prop_Concrete_Slab_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_02.fbx` |
| `SM_Prop_Concrete_Slab_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_03.fbx` |
| `SM_Prop_Concrete_Slab_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_04.fbx` |
| `SM_Prop_Concrete_Slab_Pile_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_Pile_01.fbx` |
| `SM_Prop_Concrete_Slab_Pile_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_Pile_02.fbx` |
| `SM_Prop_Concrete_Slab_Pile_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_Pile_02_Tarp.fbx` |
| `SM_Prop_Concrete_Slab_Pile_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Concrete_Slab_Pile_03.fbx` |
| `SM_Prop_Construction_Blocks_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Construction_Blocks_01.fbx` |
| `SM_Prop_Construction_Blocks_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Construction_Blocks_02.fbx` |
| `SM_Prop_Construction_Blocks_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Construction_Blocks_03.fbx` |
| `SM_Prop_Crane_Section_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crane_Section_01.fbx` |
| `SM_Prop_Crate_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_01.fbx` |
| `SM_Prop_Crate_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_02.fbx` |
| `SM_Prop_Crate_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_03.fbx` |
| `SM_Prop_Crate_Large_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_Large_01.fbx` |
| `SM_Prop_Crate_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_Stack_01.fbx` |
| `SM_Prop_Crate_Stack_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Crate_Stack_02_Tarp.fbx` |
| `SM_Prop_Drill_Bit_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drill_Bit_01.fbx` |
| `SM_Prop_Drill_Bit_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drill_Bit_02.fbx` |
| `SM_Prop_Drop_Saw_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drop_Saw_01.fbx` |
| `SM_Prop_Drop_Saw_01_Blade` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drop_Saw_01_Blade.fbx` |
| `SM_Prop_Drop_Saw_01_Saw` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drop_Saw_01_Saw.fbx` |
| `SM_Prop_Drop_Saw_01_Slide` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Drop_Saw_01_Slide.fbx` |
| `SM_Prop_Elevator_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_01.fbx` |
| `SM_Prop_Elevator_01_Mesh` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_01_Mesh.fbx` |
| `SM_Prop_Elevator_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_02.fbx` |
| `SM_Prop_Elevator_Door_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_Door_02.fbx` |
| `SM_Prop_Elevator_Frame_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_Frame_01.fbx` |
| `SM_Prop_Elevator_Frame_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Elevator_Frame_02.fbx` |
| `SM_Prop_Fence_Concrete_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_Concrete_01.fbx` |
| `SM_Prop_Fence_Concrete_Pillar_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_Concrete_Pillar_01.fbx` |
| `SM_Prop_Fence_MetalSheet_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_MetalSheet_01.fbx` |
| `SM_Prop_Fence_MetalSheet_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_MetalSheet_02.fbx` |
| `SM_Prop_Fence_MetalSheet_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fence_MetalSheet_03.fbx` |
| `SM_Prop_Fuel_Tank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fuel_Tank_01.fbx` |
| `SM_Prop_Fuel_Tank_01_Base_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Fuel_Tank_01_Base_01.fbx` |
| `SM_Prop_GasCan_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_GasCan_01.fbx` |
| `SM_Prop_Generator_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Generator_01.fbx` |
| `SM_Prop_Generator_Large_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Generator_Large_01.fbx` |
| `SM_Prop_Generator_Small_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Generator_Small_01.fbx` |
| `SM_Prop_I_Beam_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_I_Beam_01.fbx` |
| `SM_Prop_I_Beam_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_I_Beam_02.fbx` |
| `SM_Prop_Iron_Sheet_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Iron_Sheet_01.fbx` |
| `SM_Prop_Iron_Sheet_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Iron_Sheet_02.fbx` |
| `SM_Prop_Junk_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_01.fbx` |
| `SM_Prop_Junk_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_02.fbx` |
| `SM_Prop_Junk_Stack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_03.fbx` |
| `SM_Prop_Junk_Stack_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_04.fbx` |
| `SM_Prop_Junk_Stack_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_05.fbx` |
| `SM_Prop_Junk_Stack_06` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_06.fbx` |
| `SM_Prop_Junk_Stack_07` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_07.fbx` |
| `SM_Prop_Junk_Stack_08` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Junk_Stack_08.fbx` |
| `SM_Prop_Ladder_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_01.fbx` |
| `SM_Prop_Ladder_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_02.fbx` |
| `SM_Prop_Ladder_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_03.fbx` |
| `SM_Prop_Ladder_Extender_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Extender_01.fbx` |
| `SM_Prop_Ladder_Extender_Slide_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Extender_Slide_01.fbx` |
| `SM_Prop_Ladder_Folding_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Folding_01.fbx` |
| `SM_Prop_Ladder_Folding_Legs_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Folding_Legs_01.fbx` |
| `SM_Prop_Ladder_Small_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Small_01.fbx` |
| `SM_Prop_Ladder_Small_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Small_02.fbx` |
| `SM_Prop_Ladder_Small_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Small_03.fbx` |
| `SM_Prop_Ladder_Small_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Ladder_Small_04.fbx` |
| `SM_Prop_Light_Portable_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Light_Portable_01.fbx` |
| `SM_Prop_Light_Portable_Lights_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Light_Portable_Lights_01.fbx` |
| `SM_Prop_Light_Portable_Pole_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Light_Portable_Pole_01.fbx` |
| `SM_Prop_Paint_Bucket_Closed_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Bucket_Closed_01.fbx` |
| `SM_Prop_Paint_Bucket_Closed_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Bucket_Closed_01_Handle.fbx` |
| `SM_Prop_Paint_Bucket_Open_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Bucket_Open_01.fbx` |
| `SM_Prop_Paint_Bucket_Open_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Bucket_Open_01_Handle.fbx` |
| `SM_Prop_Paint_Can_Closed_Alt_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Alt_01.fbx` |
| `SM_Prop_Paint_Can_Closed_Alt_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Alt_01_Handle.fbx` |
| `SM_Prop_Paint_Can_Closed_Alt_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Alt_02.fbx` |
| `SM_Prop_Paint_Can_Closed_Alt_02_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Alt_02_Handle.fbx` |
| `SM_Prop_Paint_Can_Closed_Black_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Black_01.fbx` |
| `SM_Prop_Paint_Can_Closed_Black_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_Black_01_Handle.fbx` |
| `SM_Prop_Paint_Can_Closed_White_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_White_01.fbx` |
| `SM_Prop_Paint_Can_Closed_White_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Closed_White_01_Handle.fbx` |
| `SM_Prop_Paint_Can_Open_Alt_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Alt_01.fbx` |
| `SM_Prop_Paint_Can_Open_Alt_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Alt_01_Handle.fbx` |
| `SM_Prop_Paint_Can_Open_Alt_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Alt_02.fbx` |
| `SM_Prop_Paint_Can_Open_Alt_02_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Alt_02_Handle.fbx` |
| `SM_Prop_Paint_Can_Open_Black_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Black_01.fbx` |
| `SM_Prop_Paint_Can_Open_Black_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_Black_01_Handle.fbx` |
| `SM_Prop_Paint_Can_Open_White_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_White_01.fbx` |
| `SM_Prop_Paint_Can_Open_White_01_Handle` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Can_Open_White_01_Handle.fbx` |
| `SM_Prop_Paint_Tray_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Tray_01.fbx` |
| `SM_Prop_Paint_Tray_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Paint_Tray_02.fbx` |
| `SM_Prop_PalletStack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PalletStack_01.fbx` |
| `SM_Prop_PalletStack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PalletStack_02.fbx` |
| `SM_Prop_Pipe_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_01.fbx` |
| `SM_Prop_Pipe_Concrete_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_01.fbx` |
| `SM_Prop_Pipe_Concrete_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_02.fbx` |
| `SM_Prop_Pipe_Concrete_Huge_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Huge_01.fbx` |
| `SM_Prop_Pipe_Concrete_Huge_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Huge_02.fbx` |
| `SM_Prop_Pipe_Concrete_Huge_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Huge_03.fbx` |
| `SM_Prop_Pipe_Concrete_Huge_Corner_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Huge_Corner_01.fbx` |
| `SM_Prop_Pipe_Concrete_Large_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Large_01.fbx` |
| `SM_Prop_Pipe_Concrete_Large_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Large_02.fbx` |
| `SM_Prop_Pipe_Concrete_Large_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Large_03.fbx` |
| `SM_Prop_Pipe_Concrete_Large_Corner_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Large_Corner_01.fbx` |
| `SM_Prop_Pipe_Concrete_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Concrete_Stack_01.fbx` |
| `SM_Prop_Pipe_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Stack_01.fbx` |
| `SM_Prop_Pipe_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Pipe_Stack_02.fbx` |
| `SM_Prop_Plank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_01.fbx` |
| `SM_Prop_Plank_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_02.fbx` |
| `SM_Prop_Plank_Long_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_Long_01.fbx` |
| `SM_Prop_Plank_Long_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_Long_Stack_01.fbx` |
| `SM_Prop_Plank_Long_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plank_Long_Stack_02.fbx` |
| `SM_Prop_Plans_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_02.fbx` |
| `SM_Prop_Plans_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_03.fbx` |
| `SM_Prop_Plans_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_04.fbx` |
| `SM_Prop_Plans_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_05.fbx` |
| `SM_Prop_Plans_06` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_06.fbx` |
| `SM_Prop_Plans_07` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_07.fbx` |
| `SM_Prop_Plans_08` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_08.fbx` |
| `SM_Prop_Plans_09` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_09.fbx` |
| `SM_Prop_Plans_10` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plans_10.fbx` |
| `SM_Prop_Plant_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plant_01.fbx` |
| `SM_Prop_Plant_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plant_02.fbx` |
| `SM_Prop_Plastic_Pipe_Spool_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plastic_Pipe_Spool_01.fbx` |
| `SM_Prop_Plywood_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plywood_01.fbx` |
| `SM_Prop_Plywood_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plywood_Stack_01.fbx` |
| `SM_Prop_Plywood_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Plywood_Stack_02.fbx` |
| `SM_Prop_Portable_Saw_Stand_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Portable_Saw_Stand_01.fbx` |
| `SM_Prop_Portable_Saw_Stand_01_Roller_1` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Portable_Saw_Stand_01_Roller_1.fbx` |
| `SM_Prop_Portable_Saw_Stand_01_Roller_2` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Portable_Saw_Stand_01_Roller_2.fbx` |
| `SM_Prop_Poster_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_01.fbx` |
| `SM_Prop_Poster_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_02.fbx` |
| `SM_Prop_Poster_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_03.fbx` |
| `SM_Prop_Poster_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_04.fbx` |
| `SM_Prop_Poster_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_05.fbx` |
| `SM_Prop_Poster_06` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_06.fbx` |
| `SM_Prop_Poster_07` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Poster_07.fbx` |
| `SM_Prop_PowerBoxes_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PowerBoxes_01.fbx` |
| `SM_Prop_PowerBoxes_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PowerBoxes_02.fbx` |
| `SM_Prop_PowerBoxes_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_PowerBoxes_03.fbx` |
| `SM_Prop_Powercable_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_01.fbx` |
| `SM_Prop_Powercable_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_02.fbx` |
| `SM_Prop_Powercable_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_03.fbx` |
| `SM_Prop_Powercable_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_04.fbx` |
| `SM_Prop_Powercable_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Powercable_05.fbx` |
| `SM_Prop_Propane_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Propane_01.fbx` |
| `SM_Prop_Propane_Tall_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Propane_Tall_02.fbx` |
| `SM_Prop_Rebar_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rebar_Stack_01.fbx` |
| `SM_Prop_Rebar_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rebar_Stack_02.fbx` |
| `SM_Prop_RoadSign_Bag_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_RoadSign_Bag_01.fbx` |
| `SM_Prop_Roadblock_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roadblock_01.fbx` |
| `SM_Prop_Roadblock_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roadblock_02.fbx` |
| `SM_Prop_Roadblock_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roadblock_03.fbx` |
| `SM_Prop_Roller_Stand_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roller_Stand_01.fbx` |
| `SM_Prop_Roller_Stand_01_Roller` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roller_Stand_01_Roller.fbx` |
| `SM_Prop_Roller_Track_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Roller_Track_01.fbx` |
| `SM_Prop_RubbishBin_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_RubbishBin_01.fbx` |
| `SM_Prop_RubbishBin_01_Lid` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_RubbishBin_01_Lid.fbx` |
| `SM_Prop_Rubbish_Chute_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Chute_01.fbx` |
| `SM_Prop_Rubbish_Chute_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Chute_02.fbx` |
| `SM_Prop_Rubbish_Papers_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Papers_01.fbx` |
| `SM_Prop_Rubbish_Papers_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Papers_02.fbx` |
| `SM_Prop_Rubbish_Papers_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Rubbish_Papers_03.fbx` |
| `SM_Prop_Saw_Horse_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Saw_Horse_01.fbx` |
| `SM_Prop_Sawhorse_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Sawhorse_01.fbx` |
| `SM_Prop_Scaffold_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_01.fbx` |
| `SM_Prop_Scaffold_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_02.fbx` |
| `SM_Prop_Scaffold_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_03.fbx` |
| `SM_Prop_Scaffold_Base_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Base_01.fbx` |
| `SM_Prop_Scaffold_Ladder_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Ladder_01.fbx` |
| `SM_Prop_Scaffold_Preset_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Preset_01.fbx` |
| `SM_Prop_Scaffold_Preset_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Preset_02_Tarp.fbx` |
| `SM_Prop_Scaffold_Ramp_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Ramp_01.fbx` |
| `SM_Prop_Scaffold_Ramp_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Ramp_02.fbx` |
| `SM_Prop_Scaffold_Stackable_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Stackable_01.fbx` |
| `SM_Prop_Scaffold_Stackable_01_Tarp_1` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Stackable_01_Tarp_1.fbx` |
| `SM_Prop_Scaffold_Stackable_01_Tarp_2` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Scaffold_Stackable_01_Tarp_2.fbx` |
| `SM_Prop_Shelter_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Shelter_01.fbx` |
| `SM_Prop_Shipping_Container_01` | Storage container, later a bigger base | `FBX/SM_Prop_Shipping_Container_01.fbx` |
| `SM_Prop_Shipping_Container_Small_01` | Storage container, later a bigger base | `FBX/SM_Prop_Shipping_Container_Small_01.fbx` |
| `SM_Prop_Skip_01_Lid` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_01_Lid.fbx` |
| `SM_Prop_Skip_Large_01_Insert_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_01_Insert_01.fbx` |
| `SM_Prop_Skip_Large_01_Insert_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_01_Insert_02.fbx` |
| `SM_Prop_Skip_Large_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_02.fbx` |
| `SM_Prop_Skip_Large_02_Insert_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_02_Insert_01.fbx` |
| `SM_Prop_Skip_Large_02_Insert_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_02_Insert_02.fbx` |
| `SM_Prop_Skip_Large_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_02_Tarp.fbx` |
| `SM_Prop_Skip_Large_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_03.fbx` |
| `SM_Prop_Skip_Large_03_Door` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_03_Door.fbx` |
| `SM_Prop_Skip_Large_03_Insert_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Skip_Large_03_Insert_01.fbx` |
| `SM_Prop_Slatbox_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Slatbox_01.fbx` |
| `SM_Prop_Slatbox_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Slatbox_02.fbx` |
| `SM_Prop_Spade_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Spade_01.fbx` |
| `SM_Prop_Spotlight_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Spotlight_01.fbx` |
| `SM_Prop_StorageShelf_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_01.fbx` |
| `SM_Prop_StorageShelf_Large_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Large_01.fbx` |
| `SM_Prop_StorageShelf_Large_Pipe_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Large_Pipe_01.fbx` |
| `SM_Prop_StorageShelf_Large_Pipe_02_Tarp` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Large_Pipe_02_Tarp.fbx` |
| `SM_Prop_StorageShelf_Large_Plank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Large_Plank_01.fbx` |
| `SM_Prop_StorageShelf_Pipes_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Pipes_01.fbx` |
| `SM_Prop_StorageShelf_Plank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_StorageShelf_Plank_01.fbx` |
| `SM_Prop_SupportBeam_Extender_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_SupportBeam_Extender_01.fbx` |
| `SM_Prop_SupportBeam_Extender_Slide_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_SupportBeam_Extender_Slide_01.fbx` |
| `SM_Prop_Survey_Tool_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Survey_Tool_01.fbx` |
| `SM_Prop_Table_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Table_02.fbx` |
| `SM_Prop_Table_Saw_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Table_Saw_01.fbx` |
| `SM_Prop_Table_Saw_01_Blade` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Table_Saw_01_Blade.fbx` |
| `SM_Prop_Table_Saw_01_Guide` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Table_Saw_01_Guide.fbx` |
| `SM_Prop_Tarp_Generic_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_01.fbx` |
| `SM_Prop_Tarp_Generic_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_02.fbx` |
| `SM_Prop_Tarp_Generic_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_03.fbx` |
| `SM_Prop_Tarp_Generic_04` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_04.fbx` |
| `SM_Prop_Tarp_Generic_05` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tarp_Generic_05.fbx` |
| `SM_Prop_Tile_Stack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tile_Stack_01.fbx` |
| `SM_Prop_Tile_Stack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tile_Stack_02.fbx` |
| `SM_Prop_TireStack_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TireStack_01.fbx` |
| `SM_Prop_TireStack_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TireStack_02.fbx` |
| `SM_Prop_TireStack_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TireStack_03.fbx` |
| `SM_Prop_Tire_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tire_01.fbx` |
| `SM_Prop_Toilet_Bucket_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Toilet_Bucket_01.fbx` |
| `SM_Prop_Toilet_Bucket_Lid_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Toilet_Bucket_Lid_01.fbx` |
| `SM_Prop_ToolBox_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ToolBox_01.fbx` |
| `SM_Prop_ToolBox_Lid_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_ToolBox_Lid_01.fbx` |
| `SM_Prop_Tool_Bucket_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tool_Bucket_01.fbx` |
| `SM_Prop_Tractor_Tire_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Tractor_Tire_01.fbx` |
| `SM_Prop_TrafficLight_Directional_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TrafficLight_Directional_01.fbx` |
| `SM_Prop_Traffic_Barrel_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Traffic_Barrel_01.fbx` |
| `SM_Prop_Traffic_Barrel_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Traffic_Barrel_02.fbx` |
| `SM_Prop_TrashBag_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TrashBag_01.fbx` |
| `SM_Prop_TrashBag_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_TrashBag_02.fbx` |
| `SM_Prop_Trestle_Table_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Trestle_Table_01.fbx` |
| `SM_Prop_Vice_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Vice_01.fbx` |
| `SM_Prop_Watertank_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Watertank_01.fbx` |
| `SM_Prop_Wirespool_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wirespool_01.fbx` |
| `SM_Prop_Wirespool_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wirespool_02.fbx` |
| `SM_Prop_Wirespool_Small_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wirespool_Small_01.fbx` |
| `SM_Prop_Wood_Frame_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Frame_01.fbx` |
| `SM_Prop_Wood_Frame_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Frame_02.fbx` |
| `SM_Prop_Wood_Frame_03` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Frame_03.fbx` |
| `SM_Prop_Wood_Walkway_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Walkway_01.fbx` |
| `SM_Prop_Wood_Walkway_02` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wood_Walkway_02.fbx` |
| `SM_Prop_Wooden_Table_Top_01` | Site props: scenery now, many break or can be carried later | `FBX/SM_Prop_Wooden_Table_Top_01.fbx` |
| `SM_Tool_Battery_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Battery_01.fbx` |
| `SM_Tool_Battery_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Battery_02.fbx` |
| `SM_Tool_Battery_03` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Battery_03.fbx` |
| `SM_Tool_BoxCutter_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_BoxCutter_01.fbx` |
| `SM_Tool_BoxCutter_Blade_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_BoxCutter_Blade_01.fbx` |
| `SM_Tool_Buffer_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Buffer_01.fbx` |
| `SM_Tool_Buffer_01_Battery` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Buffer_01_Battery.fbx` |
| `SM_Tool_Buffer_01_Disk` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Buffer_01_Disk.fbx` |
| `SM_Tool_Buffer_01_Trigger` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Buffer_01_Trigger.fbx` |
| `SM_Tool_Chisel_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Chisel_01.fbx` |
| `SM_Tool_Impact_Driver_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Impact_Driver_01.fbx` |
| `SM_Tool_Impact_Driver_01_Battery` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Impact_Driver_01_Battery.fbx` |
| `SM_Tool_Impact_Driver_01_Trigger` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Impact_Driver_01_Trigger.fbx` |
| `SM_Tool_Nailgun_Trigger_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Nailgun_Trigger_01.fbx` |
| `SM_Tool_Orbital_Sander_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Orbital_Sander_01.fbx` |
| `SM_Tool_Orbital_Sander_01_Battery` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Orbital_Sander_01_Battery.fbx` |
| `SM_Tool_Paint_Brush_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Brush_01.fbx` |
| `SM_Tool_Paint_Brush_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Brush_02.fbx` |
| `SM_Tool_Paint_Roller_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Roller_01.fbx` |
| `SM_Tool_Paint_Roller_01_Brush` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Roller_01_Brush.fbx` |
| `SM_Tool_Paint_Roller_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Roller_02.fbx` |
| `SM_Tool_Paint_Roller_02_Brush` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Paint_Roller_02_Brush.fbx` |
| `SM_Tool_Pipe_Wrench_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Pipe_Wrench_01.fbx` |
| `SM_Tool_Pliers_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Pliers_01.fbx` |
| `SM_Tool_Pliers_01_1` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Pliers_01_1.fbx` |
| `SM_Tool_Screw_Driver_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Screw_Driver_01.fbx` |
| `SM_Tool_Spirit_Level_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Spirit_Level_01.fbx` |
| `SM_Tool_Square_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Square_01.fbx` |
| `SM_Tool_Tape_Measure_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Tape_Measure_01.fbx` |
| `SM_Tool_Tape_Measure_01_Tape` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Tape_Measure_01_Tape.fbx` |
| `SM_Tool_Tool_Nailgun_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Tool_Nailgun_01.fbx` |
| `SM_Tool_Trowel_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Trowel_01.fbx` |
| `SM_Tool_Trowel_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Trowel_02.fbx` |
| `SM_Tool_Wirecutter_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Wirecutter_01.fbx` |
| `SM_Tool_Wrench_01` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Wrench_01.fbx` |
| `SM_Tool_Wrench_02` | Tool on the shop shelf and in the van (props first, maybe tools later) | `FBX/SM_Tool_Wrench_02.fbx` |
