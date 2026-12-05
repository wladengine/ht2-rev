import runpy
import sys
from unittest.mock import patch
import tempfile
import unittest
from pathlib import Path

import numpy as np

converter = runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools/refine-terrain.py"))


class TerrainConverterTests(unittest.TestCase):
    def test_affine_surface_and_anchors(self):
        x, y = np.indices((17, 17))
        plane = (2*x + 9*y + 300).astype(float)
        fine = converter["subdivide"](plane, 1.)
        fx, fy = np.indices(fine.shape)
        np.testing.assert_array_equal(fine, fx + 4.5*fy + 300)
        coarse = np.random.default_rng(1).uniform(size=(17, 17))
        fine = converter["subdivide"](coarse, .65)
        np.testing.assert_array_equal(fine[::2, ::2], coarse)
        for edge in (fine[0], fine[-1], fine[:, 0], fine[:, -1], fine.diagonal()):
            np.testing.assert_allclose(edge[1::2], (edge[:-2:2] + edge[2::2]) / 2)
        self.assertGreaterEqual(fine.min(), coarse.min())
        self.assertLessEqual(fine.max(), coarse.max())

    def test_obj_cap_across_multiple_levels(self):
        coarse = np.random.default_rng(3).uniform(0, 65535, size=(13, 13))
        baseline = converter["refined_grid"](coarse, 4, 0, 0)
        smooth = converter["refined_grid"](coarse, 4, 1, .25)
        self.assertLessEqual(np.abs(smooth-baseline).max()*100/65535, .250000001)
        np.testing.assert_array_equal(smooth[::4, ::4], coarse)

    def test_world_tile_selection(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            for tile in range(3):
                x, y = np.indices((257, 257))
                (tile*10000 + x*12 + y).astype("<u2").tofile(directory / f"terrain{tile}.raw")
            world = converter["mine_grid"](directory)
            for x, y, tile in [(0, 0, 2), (0, 514, 1), (1, 514, 0), (258, 259, 0),
                               (514, 1, 0), (515, 0, 1), (768, 768, 2)]:
                self.assertEqual(world[x, y], tile*10000 + x%257*12 + y%257)

    def test_native_output_is_capped_and_exclusive(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            source = directory / "source.raw"
            dest = directory / "preview.raw"
            x, y = np.indices((257, 257))
            values = ((x + y) % 2 * 65535).astype("<u2")
            values.tofile(source)
            with patch.object(sys, "argv", ["refine", str(source), str(dest), "--strength", "1"]):
                converter["main"]()
                with self.assertRaises(FileExistsError):
                    converter["main"]()
            output = converter["read_tile"](dest)
            self.assertEqual(np.max(np.abs(output - values)), 163)
            np.testing.assert_array_equal(output[0], values[0])
            np.testing.assert_array_equal(output[:, -1], values[:, -1])
            np.testing.assert_array_equal(output.diagonal(), values.diagonal())
            self.assertEqual(source.read_bytes(), values.tobytes())

    def test_local_strength(self):
        mask = converter["influence"](81, (2, 2, 30, 30), 2)
        self.assertEqual(mask[2, 25], 0.)
        self.assertEqual(mask[20, 20], 1.)
        self.assertGreater(mask[12, 20], 0.)
        self.assertLess(mask[12, 20], 1.)


if __name__ == "__main__":
    unittest.main()
