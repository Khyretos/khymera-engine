#!/usr/bin/env python3
"""gather_assets.py picks the right pack for a name that is in several, warns when it has to guess, and brings a model's textures (TD-24)."""
import os
import subprocess
import sys
import tempfile
import unittest

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "gather_assets.py")


def write(path, data=b"x"):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode())


class GatherAssets(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = self.tmp.name
        self.packs = os.path.join(t, "packs")
        # The same crate in three packs, each with its own texture of the same name.
        for pack in ("POLYGON_BattleRoyale", "POLYGON_Construction", "POLYGON_Town"):
            fbx = b"Kaydara FBX Binary\x00\x00\x1a\x00RelativeFilename\x00S\x1c\x00\x00\x00Textures\\PolygonPack_Texture_01.png\x00"
            write(os.path.join(self.packs, pack, "Models", "SM_Prop_Crate_01.fbx"), fbx)
            write(os.path.join(self.packs, pack, "Textures", "PolygonPack_Texture_01.png"), pack)
        # An .obj with an .mtl and a map.
        write(os.path.join(self.packs, "Kit", "Models", "Barrel.obj"), "mtllib Barrel.mtl\nv 0 0 0\n")
        write(os.path.join(self.packs, "Kit", "Models", "Barrel.mtl"), "newmtl wood\nmap_Kd Textures/barrel_diffuse.png\n")
        write(os.path.join(self.packs, "Kit", "Models", "Textures", "barrel_diffuse.png"), "barrel")
        self.proj = os.path.join(t, "game")
        os.makedirs(os.path.join(self.proj, "scripts"))

    def tearDown(self):
        self.tmp.cleanup()

    def run_tool(self, *args):
        # --only: just the fake packs below, never the machine's real ones (<repo>/assets, $KHY_ASSETS_DIR), so the
        # counts and picks are the same on every machine (the PC's packs hold SM_Prop_Crate_01 four times).
        env = {k: v for k, v in os.environ.items() if k != "KHY_ASSETS_DIR"}
        r = subprocess.run([sys.executable, TOOL, self.proj, "--only", "--search", self.packs, *args],
                           capture_output=True, text=True, env=env)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout

    def lua(self, text):
        write(os.path.join(self.proj, "scripts", "game.lua"), text)

    def copied(self, *rel):
        return os.path.exists(os.path.join(self.proj, "assets", *rel))

    def test_a_name_in_several_packs_warns_and_says_which_it_took(self):
        self.lua('models.load("SM_Prop_Crate_01")\n')
        out = self.run_tool()
        self.assertIn("SM_Prop_Crate_01 is in 3 packs", out)
        with open(os.path.join(self.proj, "assets", "MANIFEST.md")) as f:
            manifest = f.read()
        self.assertIn("Guessed", manifest)

    def test_the_pack_on_the_assets_md_row_wins(self):
        self.lua('models.load("SM_Prop_Crate_01")\n')
        write(os.path.join(self.proj, "docs", "ASSETS.md"),
              "| Use | Pack | File |\n|---|---|---|\n| Crate | POLYGON_Construction | `SM_Prop_Crate_01` |\n"
              "| Hat | POLYGON_BattleRoyale | `SM_Chr_Attach_Hat_01` |\n")
        out = self.run_tool()
        self.assertNotIn("warning", out)
        self.assertTrue(self.copied("POLYGON_Construction", "Models", "SM_Prop_Crate_01.fbx"))
        self.assertFalse(self.copied("POLYGON_BattleRoyale", "Models", "SM_Prop_Crate_01.fbx"))

    def test_the_short_pack_name_on_the_assets_md_row_wins(self):
        # KD's docs/ASSETS.md says "Town", not POLYGON_Town; the road came from POLYGON_BattleRoyale-like packs (n109).
        self.lua('models.load("SM_Prop_Crate_01")\n')
        write(os.path.join(self.proj, "docs", "ASSETS.md"),
              "| Pack | Name |\n|---|---|\n| Town | `SM_Prop_Crate_01` |\n| BattleRoyale | `SM_Chr_Attach_Hat_01` |\n")
        out = self.run_tool()
        self.assertNotIn("warning", out)
        self.assertTrue(self.copied("POLYGON_Town", "Models", "SM_Prop_Crate_01.fbx"))
        self.assertFalse(self.copied("POLYGON_BattleRoyale", "Models", "SM_Prop_Crate_01.fbx"))

    def test_a_pack_picture_named_by_its_path_comes(self):
        # models.texture(t, "assets/synty/POLYGON_Town/Textures/X.png"): a picture no model names (KD's road, n109)
        write(os.path.join(self.packs, "POLYGON_Town", "Textures", "PolygonTown_Road_01.png"), "road")
        self.lua('models.texture(t, "POLYGON_Town/Textures/PolygonTown_Road_01.png")\n')
        self.run_tool()
        self.assertTrue(self.copied("POLYGON_Town", "Textures", "PolygonTown_Road_01.png"))

    def test_art_the_project_already_has_is_not_copied_again(self):
        # n111: the project is a search folder too, so its own assets/synty/X came back as assets/assets/synty/X and its
        # models/x.obj as assets/models/x.obj (KD 1714 files, 210 MB more in the playable)
        write(os.path.join(self.proj, "assets", "synty", "POLYGON_Town", "Textures", "PolygonTown_Road_01.png"), "road")
        write(os.path.join(self.proj, "models", "magnet.obj"), "mtllib magnet.mtl\nv 0 0 0\n")
        write(os.path.join(self.proj, "models", "magnet.mtl"), "newmtl m\nmap_Kd ../assets/synty/POLYGON_Town/Textures/PolygonTown_Road_01.png\n")
        self.lua('models.texture(t, "assets/synty/POLYGON_Town/Textures/PolygonTown_Road_01.png")\nmodels.load("magnet.obj")\n')
        self.run_tool()
        self.assertFalse(os.path.exists(os.path.join(self.proj, "assets", "assets")))
        self.assertFalse(self.copied("models", "magnet.obj"))
        self.assertFalse(self.copied("models", "magnet.mtl"))
        with open(os.path.join(self.proj, "assets", "MANIFEST.md")) as f:
            self.assertIn("../models/magnet.obj", f.read())

    def test_the_assistants_folder_is_neither_read_nor_taken(self):
        # n111: .khy/assistant/shots (screenshots) came in as game art, and .khy's notes named pictures as if the game did
        write(os.path.join(self.proj, ".khy", "assistant", "shots", "play-1.png"), "shot")
        write(os.path.join(self.proj, ".khy", "assistant", "notes.json"), '{"shot": "play-1.png", "crate": "SM_Prop_Crate_01"}')
        self.lua('local s = "play-1.png"\n')
        out = self.run_tool()
        self.assertIn("0 copied/found", out)
        self.assertFalse(self.copied(".khy", "assistant", "shots", "play-1.png"))
        self.assertFalse(self.copied("POLYGON_Town", "Models", "SM_Prop_Crate_01.fbx"))

    def test_a_pack_qualified_name_wins(self):
        self.lua('models.load("POLYGON_Town/SM_Prop_Crate_01")\n')
        out = self.run_tool()
        self.assertNotIn("warning", out)
        self.assertTrue(self.copied("POLYGON_Town", "Models", "SM_Prop_Crate_01.fbx"))

    def test_a_model_brings_its_texture_from_its_own_pack(self):
        self.lua('models.load("POLYGON_Town/SM_Prop_Crate_01")\n')
        self.run_tool()
        tex = os.path.join(self.proj, "assets", "POLYGON_Town", "Textures", "PolygonPack_Texture_01.png")
        self.assertTrue(os.path.exists(tex))
        with open(tex) as f:
            self.assertEqual(f.read(), "POLYGON_Town")

    def test_a_picture_folder_named_in_cpp_comes_whole(self):
        # G246: the dog file names no pictures; the game names the folders, one level each.
        write(os.path.join(self.packs, "POLYGON_Dogs", "Textures", "PolygonDog_Labrador_01.png"), "lab")
        write(os.path.join(self.packs, "POLYGON_Dogs", "Textures", "AltTextures", "PolygonDog_Labrador_02.png"), "lab2")
        write(os.path.join(self.proj, "src", "Dog.cpp"), 'const char* k[] = { "POLYGON_Dogs/Textures/*.png" };\n')
        self.run_tool()
        self.assertTrue(self.copied("POLYGON_Dogs", "Textures", "PolygonDog_Labrador_01.png"))
        self.assertFalse(self.copied("POLYGON_Dogs", "Textures", "AltTextures", "PolygonDog_Labrador_02.png"))

    def test_an_obj_brings_its_mtl_and_maps(self):
        self.lua('models.load("Barrel.obj")\n')
        self.run_tool()
        self.assertTrue(self.copied("Kit", "Models", "Barrel.mtl"))
        self.assertTrue(self.copied("Kit", "Models", "Textures", "barrel_diffuse.png"))

    def test_a_pack_with_a_material_list_brings_the_list_and_its_look(self):
        # A Synty pack: the FBX names a .psd the pack never ships; the list names the look and the atlas is _01.
        pack = os.path.join(self.packs, "POLYGON_Dungeon")
        write(os.path.join(pack, "FBX", "SM_Env_Wall_09.fbx"), b"Kaydara FBX Binary\x00..\\Textures\\Dungeons_Texture.psd\x00")
        write(os.path.join(pack, "MaterialList_PolygonDungeon.txt"),
              "Prefab Name: SM_Env_Wall_09\n    Mesh Name: SM_Env_Wall_09\n        Slot: Stone\n"
              "            Albedo: Stone_Look.png (_Albedo_Map)\n"
              "Prefab Name: SM_Env_Other\n    Mesh Name: SM_Env_Other\n        Slot: X\n            Albedo: Other_Look.png (_Albedo_Map)\n")
        for name in ("Dungeons_Texture_01.png", "Dungeons_Texture_01_A.png", "Dungeons_Texture_04_D.png", "Stone_Look.png", "Other_Look.png"):
            write(os.path.join(pack, "Textures", name))
        self.lua('models.load("SM_Env_Wall_09")\n')
        self.run_tool()
        for rel in (("MaterialList_PolygonDungeon.txt",), ("Textures", "Dungeons_Texture_01.png"),
                    ("Textures", "Dungeons_Texture_01_A.png"), ("Textures", "Stone_Look.png")):
            self.assertTrue(self.copied("POLYGON_Dungeon", *rel), rel)
        for rel in ("Other_Look.png", "Dungeons_Texture_04_D.png"):
            self.assertFalse(self.copied("POLYGON_Dungeon", "Textures", rel), rel)

    def test_a_one_line_slot_brings_the_image_it_names_without_an_extension(self):
        # Row 26: Sci-fi City's "Slot: PolygonScifi_01_A (PolygonScifi_01_A)" names no extension and no _Texture_01 atlas
        # exists, so the pistol came without any image and was drawn white. Off: KHY_OPTION_GATHER_SLOT_IMAGES=off.
        pack = os.path.join(self.packs, "POLYGON_SciFi_City")
        write(os.path.join(pack, "FBX", "SM_Wep_Pistol_01.fbx"), b"Kaydara FBX Binary\x00U:/Working/PolygonScifi_Texture.psd\x00")
        write(os.path.join(pack, "MaterialList_PolygonSciFiCity.txt"),
              "Prefab Name: SM_Wep_Pistol_01\n    Mesh Name: SM_Wep_Pistol_01\n        Slot: PolygonScifi_01_A (PolygonScifi_01_A)\n"
              "    Mesh Name: SM_Wep_Pistol_Slide_01\n        Slot: PolygonScifi_01_A (PolygonScifi_01_A)\n"
              "Prefab Name: SM_Bld_Other\n    Mesh Name: SM_Bld_Other\n        Slot: PolygonScifi_02_A (PolygonScifi_02_A)\n")
        for name in ("PolygonScifi_01_A.png", "PolygonScifi_02_A.png", "PolygonSciFiCity_Texture_Normal.png"):
            write(os.path.join(pack, "Textures", name))
        write(os.path.join(pack, "Textures", "Alternates", "PolygonScifi_01_B.png"))
        self.lua('models.load("SM_Wep_Pistol_01")\n')
        self.run_tool()
        self.assertTrue(self.copied("POLYGON_SciFi_City", "Textures", "PolygonScifi_01_A.png"))
        for rel in (("Textures", "PolygonScifi_02_A.png"), ("Textures", "PolygonSciFiCity_Texture_Normal.png"),
                    ("Textures", "Alternates", "PolygonScifi_01_B.png")):
            self.assertFalse(self.copied("POLYGON_SciFi_City", *rel), rel)

    def test_extra_txt_brings_the_models_a_name_built_at_run_time_will_ask_for(self):
        # G121: the script builds "SM_Prop_Crate_" .. n, which no string read can find; assets/EXTRA.txt names the family.
        self.lua('local id = models.load("SM_Prop_Crate_" .. n)\n')
        write(os.path.join(self.proj, "assets", "EXTRA.txt"), "SM_Prop_Crate_*  # all the crates\n")
        out = self.run_tool()
        manifest = open(os.path.join(self.proj, "assets", "MANIFEST.md"), encoding="utf-8").read()
        self.assertIn("SM_Prop_Crate_01.fbx", manifest.split("## Named but not found")[0], out)
        self.assertNotIn("SM_Prop_Crate_*", manifest.split("## Named but not found")[1])  # one extension found: nothing "missing"

    def test_add_by_name_uses_the_same_rules(self):
        write(os.path.join(self.proj, "docs", "ASSETS.md"), "| Crate | POLYGON_Town | `SM_Prop_Crate_01` |\n")
        out = self.run_tool("--add", "SM_Prop_Crate_01")
        self.assertNotIn("warning", out)
        self.assertIn("texture POLYGON_Town", out)
        self.assertTrue(self.copied("POLYGON_Town", "Models", "SM_Prop_Crate_01.fbx"))

    def test_a_model_brings_the_pictures_the_engine_draws_it_with(self):
        # A pack without a MaterialList whose FBX names no picture (MeadowForest's trees): only the engine knows
        # which pictures it finds, so the tool asks khy_impostor --list-textures (here a stand-in script).
        pack = os.path.join(self.packs, "POLYGON_MeadowForest")
        write(os.path.join(pack, "FBX", "SM_Env_Tree_Meadow_01.fbx"), b"Kaydara FBX Binary\x00")
        write(os.path.join(pack, "Textures", "Leaves_01.png"), "leaves")
        write(os.path.join(pack, "Textures", "Unused.png"), "unused")
        fake = os.path.join(self.tmp.name, "fake_impostor.py")
        write(fake, "#!%s\nprint('texture %s')\n" % (sys.executable, os.path.join(pack, "Textures", "Leaves_01.png")))
        os.chmod(fake, 0o755)
        self.lua('models.load("SM_Env_Tree_Meadow_01")\n')
        os.environ["KHY_IMPOSTOR"] = fake
        try:
            self.run_tool()
        finally:
            del os.environ["KHY_IMPOSTOR"]
        self.assertTrue(self.copied("POLYGON_MeadowForest", "Textures", "Leaves_01.png"))
        self.assertFalse(self.copied("POLYGON_MeadowForest", "Textures", "Unused.png"))


if __name__ == "__main__":
    unittest.main()
