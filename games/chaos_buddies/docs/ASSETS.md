# Chaos Buddies: assets

Which model, animation and sound the game uses, from which pack, where and when. Packs are on soucouyant in `/media/development/Software/khymera-engine/assets/synty/` (licensed to Kees, never in git). When a file is used, `python3 tools/project/gather_assets.py games/chaos_buddies` copies it into `assets/` (Kees's rule: every game has its own copy).

Status words: **MVP** (in the first playable), **later** (a named milestone), **free** (registered as usable, no plan yet).

## 1. What is used, where and when

| Use | Pack | File | When |
|---|---|---|---|
| Player and rival bodies | Universal Animation Library (Quaternius, CC0, ships with the engine) | `animations/UAL1_Standard.fbx` (the mannequin + walk/run/jump clips) | MVP |
| "Human" bodies (lobby Model row, Kees 13 Dec) | Universal Base Characters, free version (Quaternius, CC0, <https://quaternius.com>) | `assets/characters/quaternius_ubc/CB_Human_Male.fbx`, `CB_Human_Female.fbx`: `Superhero_Male/Female_FullBody` dressed by `tools/characters/ubc_dress.py` (shirt `M_Main`, trousers `M_Joints`, shoes, hair), made on the PC, not in git; the mannequin's bones in its order (`tools/characters/fbx_bone_order.py`) | now (until the action figures) |
| Climbs, vaults and wall runs | Universal Animation Library 2 (Quaternius, CC0, <https://quaternius.itch.io/universal-animation-library-2>) | `animations/UAL2.fbx`, `animations/UAL2_RM.fbx`: the game's own copy in its `assets/` (`ClimbUp_1m`, `ClimbUp_2m`, `SafetyVault`, `WallRun_L_Loop`, `WallRun_R_Loop`), not in git and not in the engine's download | MVP |
| Team bodies, Synty look | POLYGON_BattleRoyale | `SK_Chr_SportyMale_01`, `SK_Chr_SportyFemale_01`, `SK_Chr_MilitaryMale_01`, `SK_Chr_MilitaryFemale_01` | later (Q3) |
| Silly hats per team | POLYGON_BattleRoyale | `SM_Chr_Attach_Hat_*` (Bunny, Shark, Unicorn, Cupcake, Party ...) | later |
| Crate | POLYGON_Construction | `SM_Prop_Crate_01` (scaled to 0.7 m wide, always upright, D32). 15 packs share the name (BattleRoyale, Sci-Fi Space ...): the game loads it as `POLYGON_Construction/SM_Prop_Crate_01` (D36). Kees wants the brown wooden crate; if _01 is not that one, try _02 / _03 with KHY_OPTION_CRATE_MODEL | MVP |
| Parachute | POLYGON_BattleRoyale | `SM_Prop_Parachute_01` | MVP |
| Build pad | POLYGON_BattleRoyale | `SM_Env_Concrete_Base_01` | MVP |
| Computer | POLYGON_Office | `SM_Prop_Computer_Setup_01` (monitor, keyboard, tower; Kees 2026-11-23) | MVP |
| Sledgehammer (wall breaker) | POLYGON_Construction | `SM_Tool_Hammer_Sledge` (Kees 2026-11-23: replaces the pickaxe) | MVP |
| Pickaxe | POLYGON_BattleRoyale | `SM_Wep_Pickaxe_01` | free |
| Pistol | POLYGON_BattleRoyale | `SM_Wep_Pistol_Heavy_01` | MVP |
| Grenade | POLYGON_BattleRoyale | `SM_Wep_Grenade_01` | MVP |
| C4 | POLYGON_BattleRoyale | `SM_Prop_C4_01` | MVP |
| Base walls | engine breakable structures (steel + brick, task 220 materials) | the physics and the breaking are engine boxes | MVP |
| Base steel frame look | POLYGON_Construction | `SM_Prop_I_Beam_01` drawn over each steel column and beam (Kees 2026-11-23); bricks stay engine pieces so they break | MVP |
| Silenced SMG, silenced pistol, flashbang | POLYGON_Spy_Kit | `SK_Wep_SMG_01`, `SK_Wep_Pistol_01`, `SK_Wep_Flashbang_Base_01` | M2 |
| Crate drone (buildable tool, fragile) | POLYGON_Spy_Kit | `SK_Prop_Drone_01` | after the MVP (D13) |
| City maps | POLYGON_City (`POLYGON_City_SourceFiles`) | streets, apartments, shops, offices, props (register below) | M3 |
| Bat, SMG, rifle, shotgun, sniper (.50), RPG | POLYGON_BattleRoyale | `SM_Wep_Bat_01`, `SM_Wep_SubMGun_01`, `SM_Wep_Rifle_Assault_01`, `SM_Wep_Shotgun_01`, `SM_Wep_Sniper_Heavy_01`, `SM_Wep_RPG_01` + `SM_Wep_RPG_Rocket_Active_01` | M2 |
| Big bomb | POLYGON_BattleRoyale | `SM_Prop_BriefcaseBomb_01` | M2 |
| Ring park (town_park.lua) | POLYGON_Town (+ MeadowForest `SM_Env_Tree_Meadow_01`) | `SM_Prop_Playground_Swing_01` / `_Fort_01` / `_Slide_01` / `_Roundabout_01`, `SM_Prop_Fountain_01` + `_Base_01`, `SM_Prop_ParkBench_01`, `SM_Prop_RubbishBin_01`, `SM_Env_Hedge_01` / `_02`, `SM_Env_Bush_01..03`, `SM_Env_FlowerPatch_01..03` (written whole in the script so gather_assets takes the Town pack) | Ring |
| Garage lever | POLYGON_Town | `SM_Prop_Lightswitch_01` | MVP |
| Goofy guns | POLYGON_WaterGuns | `SK_Wep_Watergun_01`, `SK_Wep_Watergun_02`, `SK_Wep_WaterPistol_01` | free (a fun variant) |
| Guard tower, base dressing | POLYGON_BattleRoyale | `SM_Prop_GuardTower_01`, `SM_Prop_Barrier_*`, `SM_Prop_Barricade_01`, `SM_Prop_TankTrap_01` | M3 |
| Vehicles | POLYGON_BattleRoyale | `SM_Veh_Bike_01` (motorcycle), `SM_Veh_Buggy_01` (jeep), `SM_Veh_Truck_01`, `SM_Veh_Boat_01`, `SM_Veh_Plane_01`, each with its `_Destroyed_01` | M6 / M7 |
| Item icons on the computer | POLYGON_Icons (pack check pending) | | M2 |
| Sounds | Kees's real sound library (kireserver `Server-Media`, read only) | picks to be listed here for Kees's OK (Q7) | MVP |

## 2. Register: every model in the packs this game uses

POLYGON_Construction, POLYGON_Office, POLYGON_City and POLYGON_Spy_Kit have one file each in [assets/](assets/) (Construction 684 models, Office 794, City and Spy Kit by family). POLYGON_BattleRoyale and POLYGON_WaterGuns are listed below.

Registered as usable means: the game may load it by name (`models.load("SM_Prop_Crate_01")`), even if no script does yet. Listed from the pack folders on soucouyant, 2026-11-23.

### POLYGON_BattleRoyale (FBX/)

- **Weapons:** SM_Wep_Bat_01, SM_Wep_Crowbar_01, SM_Wep_Fireaxe_01, SM_Wep_Machete_01, SM_Wep_Pan_01, SM_Wep_Pickaxe_01, SM_Wep_RiotShield_01, SM_Wep_Pistol_Heavy_01, SM_Wep_Pistol_Revolver_01, SM_Wep_Revolver_Snub_01, SM_Wep_Pistol_Flare_01, SM_Wep_SubMGun_01, SM_Wep_SubMGun_Lite_01, SM_Wep_Rifle_Assault_01 to _05, SM_Wep_Shotgun_01, SM_Wep_Sniper_01, SM_Wep_Sniper_Heavy_01, SM_Wep_Sniper_Lite_01, SM_Wep_Sniper_Mil_01, SM_Wep_MachineGun_01, SM_Wep_Grenade_01, SM_Wep_Grenade_Smoke_01, SM_Wep_Grenade_Launcher_01, SM_Wep_RPG_01, SM_Wep_RPG_Rocket_Active_01
- **Weapon parts and ammo:** SM_Wep_Attachment_Grip_01, SM_Wep_Attachment_Redot_01, SM_Wep_Attachment_Silencer_01, SM_Wep_Ammo_BulletLarge_01, SM_Wep_Bullet_Ammo_01/_02, SM_Wep_Bullet_Ammo_Box_01/_02, SM_Wep_Bullet_Ammo_Pile_01, SM_Wep_Pistol_Ammo_01, SM_Wep_Pistol_Ammo_Box_01, SM_Wep_Pistol_Ammo_Pile_01, SM_Wep_Pistol_Bullet_01, SM_Wep_Shotgun_Ammo_01, SM_Wep_Shotgun_Ammo_Box_01, SM_Wep_Shotgun_Ammo_Pile_01, SM_Wep_Grenade_Ammo_01, SM_Wep_Grenade_Ammo_Box_01, SM_Wep_Grenade_Ammo_Pile_01, SM_Wep_Flare_Ammo_01, SM_Wep_Crosshair_01 to _05, SM_Wep_Crosshair_Sniper_01
- **Explosives:** SM_Prop_C4_01, SM_Prop_C4_02, SM_Prop_BriefcaseBomb_01, SM_Prop_MissileStack_01, SM_Prop_Propane_01, SM_Prop_Propane_Tall_01
- **Crates and drops:** SM_Prop_Crate_01, SM_Prop_Crate_Large_01, SM_Prop_Crate_Small_01, SM_Prop_Crate_Medical_01, SM_Prop_EmergencyDrop_01, SM_Prop_EmergencyDrop_Crate_01, SM_Prop_Parachute_01, SM_Prop_WeaponCase_01, SM_Prop_AmmoBox_01, SM_Prop_CardboardBox_01, SM_Prop_Slatbox_01, SM_Prop_Pallet_01, SM_Prop_Pallet_Loaded_01/_02, SM_Prop_PalletStack_01, SM_Prop_Container_01, SM_Prop_Container_Small_01
- **Base and defences:** SM_Prop_BaseWall_01, SM_Prop_BaseWall_Broken_01/_02, SM_Prop_BaseWall_Post_01, SM_Prop_GuardTower_01, SM_Prop_Barricade_01, SM_Prop_Barrier_01 to _04, SM_Prop_Barrier_Dirt_01, SM_Prop_TankTrap_01, SM_Prop_WireFence_01/_02, SM_Prop_Cinderblock_01, SM_Prop_Cinderblock_Wall_01, SM_Prop_Iron_Sheet_01 to _03, SM_Prop_Range_Wall_01 to _03, SM_Prop_Range_Wall_Door_01, SM_Prop_Range_Wall_Half_01, SM_Prop_Range_Wall_Post_01, SM_Prop_Range_Wall_Window_01, SM_Prop_Range_Trable_01, SM_Prop_Target_01, SM_Prop_Spotlight_01, SM_Prop_RadioTower_01, SM_Prop_Generator_01, SM_Prop_Transformer_01, SM_Prop_Padlock_01/_02, SM_Prop_Key_01 to _03
- **Other props:** SM_Prop_Barrel_01/_02, SM_Prop_Tire_01, SM_Prop_TireStack_01, SM_Prop_Wirespool_01/_02, SM_Prop_WoodPlank_01, SM_Prop_Portaloo_01, SM_Prop_BunkBed_01, SM_Prop_Benchpress_01, SM_Prop_MedicalBox_01/_02, SM_Prop_Bandage_01/_02, SM_Prop_Gauze_01, SM_Prop_Needle_01, SM_Prop_Pills_01/_02, SM_Prop_Rubbish_* (Bottle, Can_01/_02, Paper_01 to _03, Papers_01 to _03)
- **Buildings:** SM_Bld_House_01 to _03, SM_Bld_House_Glass_01, SM_Bld_SmallBuilding_01 to _03, SM_Bld_Tent_01/_02, SM_Bld_Warehouse_01, SM_Bld_WoodenShack_01, SM_Bld_Window_Bars_01
- **Ground and nature:** SM_Env_Beach_01, SM_Env_Beach_Staight_01/_02, SM_Env_Bridge_01/_02, SM_Env_Bridge_Broken_01, SM_Env_Bridge_Support_01, SM_Env_Bush_01 to _04, SM_Env_Concrete_Base_01, SM_Env_DirtRoad_End_01, SM_Env_DirtRoad_Straight_01, SM_Env_Dock_01, SM_Env_Dock_Poles_01, SM_Env_Grass_Circle_01/_02, SM_Env_Grass_Square_01, SM_Env_Port_* (Boat_Tie_01, Concrete_Slab_01, Wall_01/_02, Wall_Corner_01), SM_Env_Road_* (Corner_01/_02, Cross_01, Straight_01 to _03, Straight_Damaged_01 to _03, Straight_End_01, T_01), SM_Env_Rock_01/_02, SM_Env_Rubble_* (Pebbles_01 to _03, Pile_01/_02, Plank_01 to _03, Stone_01/_02), SM_Generic_Cloud_01 to _04, SM_Generic_Mountains_Grass_01/_02, SM_Generic_Mountains_Snow_01, SM_Generic_Mountains_Soft_01, SM_Generic_Small_Rocks_01/_02, SM_Generic_Tree_01 to _04, SM_Generic_TreeDead_01, SM_Generic_TreeStump_01, SM_Gerneric_Grass_Patch_01/_02
- **Vehicles:** SM_Veh_Armored_Car_01, SM_Veh_Light_Armored_Car_01, SM_Veh_Bike_01, SM_Veh_Boat_01, SM_Veh_Buggy_01, SM_Veh_Car_01, SM_Veh_Car_Clean_01, SM_Veh_Plane_01, SM_Veh_Tank_Russia_01, SM_Veh_Tank_USA_01, SM_Veh_Truck_01 (each with a `_Destroyed_01`), SM_Veh_Car_Plate_01
- **Effects:** DamageZone, FX_Bullet_Trail, SM_Particle_Smoke_01
- **Characters (FBX/Characters/):** SK_Chr_70sFemale_01, SK_Chr_BusinessMale_01, SK_Chr_GhillieSuit_01, SK_Chr_GothFemale_01, SK_Chr_MercenaryFemale_01, SK_Chr_MercenaryMale_01, SK_Chr_MilitaryFemale_01, SK_Chr_MilitaryMale_01, SK_Chr_RedneckMale_01, SK_Chr_SportsBraFemale_01, SK_Chr_SportyFemale_01/_02, SK_Chr_SportyMale_01/_02, SK_Chr_ToplessMale_01, armour SK_Chr_Attach_Female_Armor_01 to _03 and SK_Chr_Attach_Male_Armor_01 to _03, Characters.fbx (all in one)
- **Character attachments:** SM_Char_Attach_Bag_Lvl1 to Lvl3, SM_Chr_Attach_Ammo_01, Beard_02 to _07, Bedroll_01, Earmuffs_01, Eyepatch_01, Facemask_01 to _03, Female_01/_02, GasMask_01, Glasses_01, hair (Female_Default_Hair_01, Female_Hair_01, Female_Hair_Pigtails_01, Male_Default_Hair_01, Male_Hair_01 to _07), hats (Bandana, Beanie, Beer, Bunny, Cap, Captian, Cowboy, Crown, Cupcake, Elf, Fez, FlatTop, Football, IceCream, Irish, Knight, Mexican, Mil, Party, Pot, Racoon, Roadcone, Roman, Samurai, Shark, Squid, Tacticle, Turban, Unicorn), Pouch_01 to _08, Scarf_01/_02, patches SM_Chr_Patch_* (Flag, Leaf, Medic_01/_02, Rank_01 to _03, Star_01/_02)

### POLYGON_WaterGuns (FBX/)

SK_Wep_Watergun_01, SK_Wep_Watergun_02, SK_Wep_WaterPistol_01

### Packs to look at next (not registered yet)

POLYGON_Prototype (grey-box shapes, team colours), POLYGON_Kids and POLYGON_Plushies (a softer cartoon look for the Hanna-Barbera goal), POLYGON_Icons (computer cards), POLYGON_Particle_FX (explosions), POLYGON_QuadBike (a small vehicle), INTERFACE_SciFi_Soldier_HUD (HUD pieces).
