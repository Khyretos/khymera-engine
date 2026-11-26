#!/usr/bin/env python3
"""Makes docs/ASSETS.md and scripts/00_assets.lua from the file lists of the Synty packs the game uses
(POLYGON_Construction, POLYGON_Office, POLYGON_Town).

Every model in those packs is listed, so every one is usable by the game (by name, through
models.load). The ROLES table below says which ones the game uses, for what and when; a
model not in ROLES is still listed under "registered, no part yet".

Run from anywhere:
    python3 games/kreative_destruction/tools/make_asset_list.py

Each pack's file list (docs/pack/<pack>.files.txt) comes from Kees's PC (assets/synty/<pack>; the
packs themselves are never in git). To refresh one there:
    cd assets/synty/<pack> && find FBX Characters -name '*.fbx' -not -path '*Unreal*' | sort
A new pack: add its file list and a line to PACKS.
To change what a model is for, edit ROLES and run this again.
"""
import pathlib
import re

HERE = pathlib.Path(__file__).resolve().parent.parent

# name (exact, or a prefix ending in '*') -> (part in the game, when)
# when: "MVP" = the first playable version; "P2".."P6" = the later phases in TASKS.md.
CONSTRUCTION = [
    # tools in your hands (docs/SPEC.md section 3)
    ("SM_Tool_Hammer_Claw", "Tool: claw hammer, the one you start with (power 1)", "MVP"),
    ("SM_Tool_Hammer_Sledge", "Tool: sledgehammer, the first thing you buy ($150, power 4)", "MVP"),
    ("SM_Tool_Hammer_Mallet", "Tool: mallet ($60, power 2, fast swings)", "P2"),
    ("SM_Tool_Crowbar_01", "Tool: crowbar, prise planks and boards off whole (pay more)", "P2"),
    ("SM_Tool_Prybar_01", "Tool: pry bar, as the crowbar, smaller", "P2"),
    ("SM_Tool_Handsaw_0*", "Tool: handsaw, cut beams and plywood (needs engine cut E3)", "P3"),
    ("SM_Tool_Circular_Saw_01*", "Tool: circular saw, faster cuts (body, battery, blade, trigger)", "P3"),
    ("SM_Tool_Saber_Saw_01*", "Tool: saber saw, cuts beams in place", "P3"),
    ("SM_Tool_Angle_Grinder_01*", "Tool: angle grinder, cuts steel and rebar (sparks)", "P3"),
    ("SM_Tool_Concrete_Saw_01*", "Tool: concrete saw, cuts slabs into pieces you can carry", "P4"),
    ("SM_Tool_Concrete_Breaker_Hand_01*", "Tool: hand breaker, floors and walls, some recoil", "P4"),
    ("SM_Tool_Concrete_Breaker_Jackhammer_01*", "Tool: jackhammer, foundations and vaults, strong recoil to hold steady", "P4"),
    ("SM_Tool_Drill_*", "Tool: drill, holes for C4 later; prop on the shop shelf before", "P5"),
    ("SM_Tool_Torch_01*", "Tool: torch (flashlight) for dark rooms and vaults", "P4"),
    ("SM_Tool_*", "Tool on the shop shelf and in the van (props first, maybe tools later)", "later"),
    # small items
    ("SM_Item_Flask_Mug_01", "Buff: coffee, more speed for a while (VN46)", "P2"),
    ("SM_Item_Alcohol_0*", "Buff: the stamina drink Kees named (alcohol); open question Q1", "P2"),
    ("SM_Item_Clipboard_01", "The foreman's clipboard (in his hand)", "MVP"),
    ("SM_Item_WalkieTalkie_01", "C4 detonator later (the destruction demo uses it the same way)", "P5"),
    ("SM_Item_Radio_01", "Radio in the base: the game's music comes from it", "P2"),
    ("SM_Item_Hammer_*", "World copies of the hammers: a hammer lying in the van to pick up", "P2"),
    ("SM_Item_*", "Small items: shop shelf, van interior, things lying in houses", "later"),
    # the base and the skip
    ("SM_Bld_Portable_Office_01", "The base: the portable office with the computer (shop)", "MVP"),
    ("SM_Bld_Portable_Office_Door_01", "The base's door", "MVP"),
    ("SM_Bld_Portable_Office_Glass_01", "The base's windows", "MVP"),
    ("SM_Bld_Portable_Office_*", "Second base look (when you can buy a bigger base)", "later"),
    ("SM_Prop_Skip_Large_01", "The skip (the container): drop pieces in to get paid (the PC: SM_Prop_Skip_01 is a small wheelie bin)", "MVP"),
    ("SM_Prop_Skip_01", "A small wheelie bin (junk sorting, P3 recycling)", "P3"),
    ("SM_Prop_Table_01", "Table in the base under the computer", "MVP"),
    ("SM_Prop_Chair_Folding_01", "Chair in the base", "MVP"),
    ("SM_Prop_Drink_Dispenser_01", "Water cooler in the base (rest: stamina back faster)", "P2"),
    ("SM_Prop_Radio_01", "Site radio (music, the foreman's jokes)", "P2"),
    ("SM_Prop_Plans_01", "House plans on the base's table: the job sheet (what the house is made of)", "MVP"),
    ("SM_Prop_Portaloo_*", "Portaloo on the site (a goofy place to knock a friend into)", "MVP"),
    # vehicles
    ("SK_Veh_Pickup_01", "Your van/ute, parked by the base (driving it: later)", "MVP"),
    ("SK_Veh_Pickup_01_*", "The ute's canopy and toolbox", "MVP"),
    ("SM_Veh_Pickup_Light_01", "The ute's light bar", "MVP"),
    ("SK_Veh_Trailer_0*", "Trailer: tow the base to the next house (VN46 relocate the base)", "P3"),
    ("SK_Veh_Truck_01_DumpsterTray", "The skip truck: carry a full skip to the tip (VN44)", "P3"),
    ("SK_Veh_Truck_01", "The truck itself (cab and chassis)", "P3"),
    ("SK_Veh_Truck_01_DumpTray_0*", "Dump truck trays: loose rubble to the tip", "P3"),
    ("SM_Veh_Truck_01_DumpTray_0*", "Dirt load in the dump tray", "P3"),
    ("SK_Veh_Crane_01*", "Crane and wrecking balls: drive the wrecking ball (VN44)", "P5"),
    ("SK_Veh_Excavator_02_Breaker_01", "Excavator breaker arm", "P5"),
    ("SK_Veh_Excavator_*", "Excavators: dig foundations, knock walls", "P5"),
    ("SM_Veh_Excavator_*", "Excavator buckets", "P5"),
    ("SM_Veh_Bulldozer_01", "Bulldozer: push rubble", "P5"),
    ("SK_Veh_Loader_01", "Loader: scoop rubble into the truck", "P5"),
    ("SM_Veh_Loader_01_Bucket", "Loader bucket", "P5"),
    ("SK_Veh_Mini_Loader_0*", "Mini loader (bobcat): the first vehicle you can buy", "P4"),
    ("SK_Veh_*", "Other site vehicles (parked props first)", "later"),
    # people
    ("SK_Chr_Inspector_Male_01", "The foreman (tutorial), with the clipboard", "MVP"),
    ("SK_Chr_Builder_*", "Player looks for profiles and co-op (Bob the Constructor, Sarah the Destroyer)", "P6"),
    ("SK_Chr_Inspector_Female_01", "Second foreman / job inspector", "P6"),
    ("SM_Chr_Attach_Helmet*", "Hard hat on the player: 'don't forget your helmet'", "P2"),
    ("SM_Chr_*", "Character attachments (helmets, ear muffs, glasses...) for customisation", "P6"),
    # what you break (needs engine E2: a breakable drawn as a model)
    ("SM_Bld_House_*", "House parts: walls, doors, windows, corners, ceilings, roof trusses. The houses after E2", "P2"),
    ("SM_Bld_ConcreteFrame_*", "Concrete frame buildings (big jobs)", "P4"),
    ("SM_Bld_ConcreteRebar_*", "Concrete with rebar showing (half-broken look, steel to cut)", "P4"),
    ("SM_Bld_Concrete_*", "Concrete floors, slabs, pillars, walls (big jobs, foundations)", "P4"),
    ("SM_Bld_Crane_*", "Tower crane parts: the big site, the wrecking ball crane", "P5"),
    ("SM_Bld_*", "Other site buildings (tanks, retaining walls, smoke stack): scenery, later targets", "later"),
    # site dressing (MVP)
    ("SM_Prop_Fence_Wire_*", "Site fence round the plot", "MVP"),
    ("SM_Prop_Cone_*", "Traffic cones at the kerb", "MVP"),
    ("SM_Prop_Barrier_*", "Barriers at the site entrance", "MVP"),
    ("SM_Prop_Pallet_*", "Pallets lying on the site", "MVP"),
    ("SM_Prop_Wheelbarrow_*", "Wheelbarrow: standing there in the MVP, a cart you push in P2", "MVP"),
    ("SM_Prop_Sign_*", "Site signs ('Hard hat area')", "MVP"),
    ("SM_Prop_Floodlights_*", "Floodlights by the base", "MVP"),
    ("SM_Prop_Plank_Stack_*", "Stack of planks by the base", "MVP"),
    ("SM_Prop_Rubble_Concrete_*", "Rubble piles (scenery; small pieces of concrete look)", "P4"),
    ("SM_Prop_HandTrolley_*", "Hand trolley: carry two heavy pieces at once", "P3"),
    ("SM_Prop_Shipping_Container_*", "Storage container, later a bigger base", "later"),
    ("SM_Prop_*", "Site props: scenery now, many break or can be carried later", "later"),
    ("SM_Env_*", "Ground, dirt piles, plants, trees round the site", "later"),
    ("SM_Generic_*", "Generic pieces (ground tiles, sky), scenery", "later"),
]

# Furniture and junk inside the houses (D-24, D-29): broken or carried to the container, paid by material.
HOUSE_THINGS = [
    ("SM_Prop_Chair_0*", "Furniture: chair (wood/metal), carry or break", "MVP"),
    ("SM_Prop_Table_0*", "Furniture: table", "MVP"),
    ("SM_Prop_DiningTable_*", "Furniture: dining table", "MVP"),
    ("SM_Prop_DiningChair_*", "Furniture: dining chair", "MVP"),
    ("SM_Prop_Shelf_0*", "Furniture: shelf", "MVP"),
    ("SM_Prop_Bookshelf_*", "Furniture: bookshelf (wood, paper)", "MVP"),
    ("SM_Prop_CardboardBox_0*", "Junk: cardboard box (paper stream later)", "MVP"),
    ("SM_Prop_CoffeeMachine_01", "Junk: the old coffee machine (Kees 14:10)", "MVP"),
    ("SM_Prop_Bed_Single_0*", "Furniture: single bed (Kees 14:10)", "MVP"),
    ("SM_Prop_Bed_*", "Furniture: beds", "P2"),
    ("SM_Prop_TrashBag_*", "Junk: rubbish bag (rest stream later)", "MVP"),
    ("SM_Prop_Rubbish_*", "Junk: rubbish lying about", "MVP"),
    ("SM_Env_DirtPatch_*", "Dirt in the house: shovel it into the container (later)", "P2"),
    ("SM_Prop_Couch_*", "Furniture: couch (heavy: two hands or two players)", "P2"),
    ("SM_Prop_Fridge*", "Appliance: fridge (metal stream later)", "P2"),
    ("SM_Prop_Kitchen_Fridge_*", "Appliance: fridge (metal stream later)", "P2"),
    ("SM_Prop_Microwave_*", "Appliance: microwave", "P2"),
    ("SM_Prop_Kettle_*", "Appliance: kettle", "P2"),
    ("SM_Prop_Computer_*", "Electronics: computer parts (e-waste stream later)", "P2"),
    ("SM_Prop_Monitor_*", "Electronics: old monitor", "P2"),
    ("SM_Prop_TV*", "Electronics: TV and cabinet", "P2"),
    ("SM_Prop_Wardrobe_*", "Furniture: wardrobe", "P2"),
    ("SM_Prop_Dresser_*", "Furniture: dresser", "P2"),
    ("SM_Prop_Desk_*", "Furniture: desk", "P2"),
    ("SM_Prop_Lamp*", "Furniture: lamp", "P2"),
    ("SM_Prop_Plant_*", "House plant (green waste later)", "P2"),
    ("SM_Prop_PotPlant_*", "House plant (green waste later)", "P2"),
    ("SM_Prop_Cabinet*", "Furniture: cabinet", "P2"),
    ("SM_Prop_KitchenCabinet_*", "Furniture: kitchen cabinet", "P2"),
    ("SM_Prop_Kitchen_Cabinet_*", "Furniture: kitchen cabinet", "P2"),
    ("SM_Prop_*", "Prop: furnish houses and offices, break or carry it", "later"),
    ("SM_Bld_*", "Building parts (office/town houses): later jobs after E2", "later"),
    ("SM_Env_*", "Street and garden scenery", "later"),
    ("SM_Veh_*", "Cars on the street (scenery; later something to crush)", "later"),
    ("SK_Chr_*", "People (neighbours, office workers): scenery later", "later"),
    ("SM_Chr_*", "Character attachments", "later"),
    ("SM_Item_*", "Small items lying in houses", "later"),
    ("SM_Sign_*", "Signs", "later"),
]

PACKS = [
    ("POLYGON_Construction", CONSTRUCTION, "The site, the tools, the base, the vehicles (the game's main pack)"),
    ("POLYGON_Office", HOUSE_THINGS, "Furniture, electronics and junk inside offices and houses (D-24)"),
    ("POLYGON_Town", HOUSE_THINGS, "Home furniture (beds, couches, kitchens), the street round the site (D-24)"),
]

WHEN_ORDER = {"MVP": 0, "P2": 1, "P3": 2, "P4": 3, "P5": 4, "P6": 5, "later": 6}
WHEN_TEXT = {
    "MVP": "MVP: the first playable version",
    "P2": "P2: more tools, buffs, house parts and furniture",
    "P3": "P3: recycling, saws, trailer, skip truck",
    "P4": "P4: concrete, breakers, first vehicle",
    "P5": "P5: big machines, wrecking ball, C4",
    "P6": "P6: profiles, co-op looks",
    "later": "Registered, no part yet (usable by name any time)",
}


def role_for(roles, name):
    for pattern, part, when in roles:
        if pattern.endswith("*"):
            if name.startswith(pattern[:-1]):
                return part, when
        elif name == pattern:
            return part, when
    return "No part yet", "later"


def lua_str(text):
    return text.replace("\\", "\\\\").replace('"', '\\"')


def main():
    rows = []  # (when order, when, pack, name, file, part)
    for pack, roles, _ in PACKS:
        listing = HERE / f"docs/pack/{pack}.files.txt"
        for f in [l.strip() for l in listing.read_text().splitlines() if l.strip()]:
            name = pathlib.PurePosixPath(f).stem
            part, when = role_for(roles, name)
            rows.append((WHEN_ORDER[when], when, pack, name, f, part))
    rows.sort()

    out = []
    out.append("# Kreative Destruction: assets\n\n")
    out.append("Made by `tools/make_asset_list.py` (edit its role tables, not this file). Every model of the packs below is ")
    out.append("registered here, so the game can use any of them by name: `models.load(\"POLYGON_Construction/SM_Prop_Skip_01\")`, ")
    out.append("or `shared.assets.find(\"skip\")` in a script (`scripts/00_assets.lua`). The packs live on Kees's PC under ")
    out.append("`assets/synty/` and are never in git; the models the game actually uses are copied into this game's `assets/` ")
    out.append("by `tools/project/gather_assets.py` (`assets/MANIFEST.md`).\n\n")
    out.append("Sounds come from Kees's own sound library (`assets/sounds/sound_events.yaml`, on the PC): wood, brick and ")
    out.append("metal hits, the coin for a payout. Animations: the UAL (Universal Animation Library) clips the template ")
    out.append("already uses, plus a two-handed swing for the sledgehammer (docs/DECISIONS.md D-09). Climbs, vaults and wall ")
    out.append("runs: Universal Animation Library 2 by Quaternius (CC0, <https://quaternius.itch.io/universal-animation-library-2>), ")
    out.append("the game's own `assets/animations/UAL2.fbx` and `UAL2_RM.fbx`, not in git and not in the engine's download.\n\n")
    out.append("| Pack | What it is for | Models |\n|---|---|---|\n")
    for pack, _, why in PACKS:
        out.append(f"| {pack} | {why} | {sum(1 for r in rows if r[2] == pack)} |\n")
    counts = {}
    for r in rows:
        counts[r[1]] = counts.get(r[1], 0) + 1
    out.append("\n| When | Models |\n|---|---|\n")
    for w in sorted(counts, key=lambda k: WHEN_ORDER[k]):
        out.append(f"| {WHEN_TEXT[w]} | {counts[w]} |\n")
    current = None
    for _, when, pack, name, f, part in rows:
        if when != current:
            current = when
            out.append(f"\n## {WHEN_TEXT[when]}\n\n| Pack | Model | Part in the game | File in the pack |\n|---|---|---|---|\n")
        out.append(f"| {pack.replace('POLYGON_', '')} | `{name}` | {part} | `{f}` |\n")
    (HERE / "docs/ASSETS.md").write_text("".join(out))

    lua = []
    lua.append("-- 00_assets.lua: every model of the Synty packs this game uses, with the part it plays in the game.\n")
    lua.append("-- Made by tools/make_asset_list.py from docs/pack/*.files.txt; don't edit by hand.\n")
    lua.append("-- It loads first (scripts load in name order) and puts the list in shared.assets for every script:\n")
    lua.append("--   local A = shared.assets; models.load(A.path(\"SM_Prop_Skip_01\"))  -- \"POLYGON_Construction/SM_Prop_Skip_01\"\n")
    lua.append("--   A.find(\"bed\") -> the models whose name or part mentions \"bed\" (every pack).\n\n")
    lua.append("local A = { packs = {")
    lua.append(", ".join(f'"{p}"' for p, _, _ in PACKS))
    lua.append("}, list = {\n")
    for _, when, pack, name, f, part in sorted(rows, key=lambda r: (r[2], r[3])):
        lua.append(f"  {{ pack = \"{pack}\", name = \"{name}\", file = \"{f}\", part = \"{lua_str(part)}\", when = \"{when}\" }},\n")
    lua.append("} }\n\n")
    lua.append("-- \"POLYGON_Town/SM_Prop_Bed_Single_01\" -> its entry; a bare name finds the first pack that has it.\n")
    lua.append("A.byPath, A.byName = {}, {}\n")
    lua.append("for _, m in ipairs(A.list) do\n  A.byPath[m.pack .. \"/\" .. m.name] = m\n  A.byName[m.name] = A.byName[m.name] or m\nend\n\n")
    lua.append("-- The name models.load takes: \"Pack/Name\", from a bare name (Construction first) or a \"Pack/Name\".\n")
    lua.append("function A.path(name, pack)\n  if pack then return pack .. \"/\" .. name end\n")
    lua.append("  local m = A.byPath[name] or A.byName[name]\n  if not m then return nil end\n  return m.pack .. \"/\" .. m.name\nend\n\n")
    lua.append("function A.find(word)\n  word = string.lower(word)\n  local found = {}\n")
    lua.append("  for _, m in ipairs(A.list) do\n")
    lua.append("    if string.find(string.lower(m.name), word, 1, true) or string.find(string.lower(m.part), word, 1, true) then\n")
    lua.append("      found[#found + 1] = m\n    end\n  end\n  return found\nend\n\nshared.assets = A\n")
    (HERE / "scripts/00_assets.lua").write_text("".join(lua))
    print(f"{len(rows)} models: " + ", ".join(f"{w} {counts[w]}" for w in sorted(counts, key=lambda k: WHEN_ORDER[k])))


if __name__ == "__main__":
    main()
