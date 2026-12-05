import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


class CameraTest(unittest.TestCase):
    def test_fixed_camera_keeps_complete_cells_and_engine_coordinates(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'fixed_camera_test'
            subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(source),
                            str(HERE / 'fixed_camera_test.c'), str(source / 'camera.c'), '-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_subpixel_cell_masks_share_exact_edges(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'camera_seams_test'
            subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(source),
                            str(HERE / 'camera_seams_test.c'), str(source / 'camera.c'), '-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_source_tracking_and_uniform_scale(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'camera_test'
            subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(source),
                            str(HERE / 'camera_test.c'), str(source / 'camera.c'), '-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
