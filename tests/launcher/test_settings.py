import runpy
import tempfile
import unittest
from pathlib import Path


launcher = runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools/launcher.pyw"))


class SettingsTests(unittest.TestCase):
    def test_legacy_ini_and_independent_race_settings(self):
        with tempfile.TemporaryDirectory() as folder:
            ini = Path(folder) / "TRUCK.INI"
            original = "[GaMe]\r\ngradualfreightrivals = 0  ; проверка\r\n[CAR]\r\nunknown=x".encode("cp1251")
            ini.write_bytes(original)
            launcher["write_changes"](ini, [])
            self.assertEqual(ini.read_bytes(), original)
            launcher["write_changes"](ini, [("GAME", "GradualFreightRivals", True),
                                            ("RENDER", "ExperimentalNightLighting", True)])
            self.assertEqual(ini.read_bytes(), original.replace(b"= 0", b"= 1") +
                             b"\r\n[RENDER]\r\nExperimentalNightLighting=1\r\n")
            cfg = launcher["GameConfig"](ini.read_bytes())
            self.assertTrue(cfg.value("GAME", "GradualFreightRivals"))
            self.assertFalse(cfg.value("GAME", "FreightRivalDrivetrain"))
            self.assertTrue(cfg.value("RENDER", "ExperimentalNightLighting"))

    def test_typeface_retains_all_family_ids(self):
        cfg = launcher["GameConfig"](b"[ENV]\nPanelTypeface=0 ; keep\nEnhancedFonts=0\n")
        for family in range(5):
            cfg.change("ENV", "PanelTypeface", family)
            restored = launcher["GameConfig"](b"".join(cfg.lines))
            self.assertEqual(restored.number("ENV", "PanelTypeface"), family)
            self.assertFalse(restored.value("ENV", "EnhancedFonts"))
            self.assertIn(b" ; keep", b"".join(cfg.lines))

    def test_insert_before_other_section_and_disable(self):
        cfg = launcher["GameConfig"](b"[ENV]\n[GAME]\nSmoothMap=1\n")
        cfg.change("ENV", "SmoothMap", True)
        cfg.change("ENV", "SmoothMap", False)
        self.assertEqual(b"".join(cfg.lines), b"[ENV]\nSmoothMap=0\n[GAME]\nSmoothMap=1\n")


    def test_fullscreen_qhd_and_return_to_windowed(self):
        with tempfile.TemporaryDirectory() as folder:
            game = Path(folder) / "TRUCK.INI"
            wrapper = Path(folder) / "d2gi.ini"
            game.write_bytes(b"[ENV]\r\nPanelTypeface=3\r\n[EFFECTS]\r\nvideo=322\r\n")
            wrapper.write_bytes(b"[VIDEO]\r\nWidth = 1600\r\nHeight = 1200\r\n"
                                b"WindowMode = windowed ; keep\r\nEnableVSync=1\r\n")
            cfg = launcher["GameConfig"]
            for mode, size, native, video in (
                ("borderless", (2560, 1440), 1440, 322),
                ("windowed", (1024, 768), 0, 306),
            ):
                output, playfield = launcher["display_changes"](
                    cfg(wrapper.read_bytes()), cfg(game.read_bytes()), mode, size)
                launcher["write_changes"](wrapper, output)
                launcher["write_changes"](game, playfield)
                stage = cfg(wrapper.read_bytes())
                assert_bytes = f"WindowMode = {mode} ; keep\r\n".encode()
                self.assertIn(assert_bytes, wrapper.read_bytes())
                self.assertEqual(stage.text("VIDEO", "WindowMode"), mode)
                self.assertEqual((stage.number("VIDEO", "Width"), stage.number("VIDEO", "Height")), size)
                self.assertEqual(stage.number("VIDEO", "EnableVSync"), 1)
                play = cfg(game.read_bytes())
                self.assertEqual(play.number("ENV", "NativePlayfieldHeight"), native)
                self.assertEqual(play.number("ENV", "PanelTypeface"), 3)
                self.assertEqual(play.number("EFFECTS", "video"), video)
                self.assertEqual(launcher["display_changes"](stage, play, mode, size), ([], []))


if __name__ == "__main__":
    unittest.main()
