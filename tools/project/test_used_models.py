import os
import tempfile
import unittest

import used_models


def write(root, rel, text=""):
    path = os.path.join(root, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as fh:
        fh.write(text)


class UsedModelsTest(unittest.TestCase):
    def test_only_models_the_game_names_are_listed(self):
        with tempfile.TemporaryDirectory() as g:
            for name in ("SM_Bld_House_01", "SM_Prop_Cup_01", "SM_Env_Tree_02"):
                write(g, "assets/synty/Pack/FBX/%s.fbx" % name)
            write(g, "levels/town.level.json", '{"items":[{"model":"synty/Pack/FBX/SM_Bld_House_01.fbx"}]}')
            write(g, "scripts/main.lua", 'models.add("sm_env_tree_02")')
            self.assertEqual(used_models.used_models(g), ["sm_bld_house_01", "sm_env_tree_02"])

    def test_a_name_inside_a_longer_name_is_not_a_hit(self):
        with tempfile.TemporaryDirectory() as g:
            write(g, "assets/SM_House_01.fbx")
            write(g, "scripts/a.lua", 'local x = "SM_House_01_Door"')
            self.assertEqual(used_models.used_models(g), [])

    def test_assets_folder_text_is_not_a_source(self):
        with tempfile.TemporaryDirectory() as g:
            write(g, "assets/SM_Rock_01.fbx")
            write(g, "assets/MANIFEST.md", "SM_Rock_01")
            self.assertEqual(used_models.used_models(g), [])


if __name__ == "__main__":
    unittest.main()
