"""Tests for vehfit_sheet.py (G669): the vehicle fit run's log read into vehicles, shots found by frame, index.md."""
import pathlib
import tempfile
import unittest

import vehfit_sheet as vs

LOG = """[info] build 404fd35acc
[info] lua: VFITSHOTS 99 114 129 144 159 174
[info] lua: VFITVIEWS front back left right top close
[info] lua: VFITSHOT POLYGON_Construction/SK_Veh_Truck_01 (container truck) | front | 99
[info] lua: VFITSHOT POLYGON_Construction/SK_Veh_Truck_01 (container truck) | back | 114
[info] lua: VFITSHOT POLYGON_Construction/SK_Veh_Truck_01 (container truck) | close | 174
[info] lua: VFITTILT POLYGON_Construction/SK_Veh_Truck_01 (container truck) leans 1.5 deg (nose up 0.4 deg)
[info] lua: VFIT POLYGON_Construction/SK_Veh_Truck_01 (container truck) fits false worst 0.400 checked 22 parts 2 hidden 0
[info] lua: VFITP POLYGON_Construction/SK_Veh_Truck_01 (container truck) legs depth 0.120 bone calf_l count 4 at 1.00 0.50 2.00
[info] lua: VFITP POLYGON_Construction/SK_Veh_Truck_01 (container truck) feet depth 0.400 bone foot_l count 9 at 1.00 0.20 2.00
[info] lua: VFITSHOT POLYGON_Street_Racer/SM_Veh_Motorbike_01 | front | 264
[info] lua: VFIT POLYGON_Street_Racer/SM_Veh_Motorbike_01 fits true worst 0.000 checked 22 parts 0 hidden 0
[info] lua: VFITSKIP models/pickup_standin.obj (not installed)
"""


class ReadLog(unittest.TestCase):
    def test_each_vehicle_gets_its_shots_fit_tilt_and_parts_deepest_first(self):
        run = vs.read_log(LOG)
        self.assertEqual(run["build"], "build 404fd35acc")
        self.assertEqual(run["views"], ["front", "back", "left", "right", "top", "close"])
        self.assertEqual(len(run["vehicles"]), 2)
        truck = run["vehicles"][0]
        self.assertEqual(truck["name"], "POLYGON_Construction/SK_Veh_Truck_01 (container truck)")
        self.assertEqual(truck["shots"], {"front": 99, "back": 114, "close": 174})
        self.assertFalse(truck["fits"])
        self.assertAlmostEqual(truck["worst"], 0.4)
        self.assertEqual(truck["checked"], 22)
        self.assertEqual([p["part"] for p in truck["parts"]], ["feet", "legs"])
        self.assertEqual(truck["parts"][0]["bone"], "foot_l")
        self.assertTrue(truck["tilt"].startswith("leans 1.5 deg"))
        bike = run["vehicles"][1]
        self.assertTrue(bike["fits"])
        self.assertEqual(bike["parts"], [])
        self.assertEqual(run["skipped"], ["models/pickup_standin.obj (not installed)"])

    def test_an_old_log_keeps_the_default_views(self):
        run = vs.read_log("VFIT a fits true worst 0.000 checked 3 parts 0 hidden 0\n")
        self.assertEqual(run["views"], vs.VIEWS_DEFAULT)
        self.assertEqual(run["build"], "")


class Shots(unittest.TestCase):
    def test_a_shot_is_found_by_its_whole_frame_number(self):
        with tempfile.TemporaryDirectory() as d:
            folder = pathlib.Path(d)
            for n in ("vehfit-0099.png", "vehfit-0199.png", "frame_1099.jpg", "notes.txt"):
                (folder / n).write_bytes(b"")
            self.assertEqual(vs.shot_for(folder, 99).name, "vehfit-0099.png")
            self.assertEqual(vs.shot_for(folder, 1099).name, "frame_1099.jpg")
            self.assertIsNone(vs.shot_for(folder, 9))
            self.assertIsNone(vs.shot_for(folder, 114))

    def test_file_names_keep_the_model_and_label(self):
        self.assertEqual(vs.file_name("POLYGON_Construction/SK_Veh_Truck_01 (container truck)"), "SK_Veh_Truck_01-container-truck")
        self.assertEqual(vs.file_name("models/pickup_standin.obj"), "pickup_standin.obj")


class Index(unittest.TestCase):
    def test_a_dry_run_writes_the_index_with_flagged_parts_and_skips(self):
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)
            (root / "run.log").write_text(LOG, encoding="utf-8")
            (root / "shots").mkdir()
            self.assertEqual(vs.main([str(root / "run.log"), str(root / "shots"), str(root / "out"), "--dry-run"]), 0)
            text = (root / "out" / "index.md").read_text(encoding="utf-8")
            self.assertIn("Run: build 404fd35acc", text)
            self.assertIn("2 vehicles, 1 with parts through the shell, 1 skipped.", text)
            self.assertIn("does NOT fit: worst 0.40 m through the shell, 2 part(s) flagged", text)
            self.assertIn("feet 40 cm (foot_l, 9 points)", text)
            self.assertIn("SK_Veh_Truck_01-container-truck.png", text)
            self.assertIn("models/pickup_standin.obj (not installed)", text)

    def test_a_log_without_fit_lines_fails(self):
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)
            (root / "run.log").write_text("[info] build 404fd35acc\n", encoding="utf-8")
            self.assertEqual(vs.main([str(root / "run.log"), str(root), str(root / "out"), "--dry-run"]), 1)


if __name__ == "__main__":
    unittest.main()
