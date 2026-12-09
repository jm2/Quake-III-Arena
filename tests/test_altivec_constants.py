"""cmake/altivec_constants.py finds vector loads and stores through TOC addresses (#28)."""
from pathlib import Path
import importlib.util
import stat
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "cmake/altivec_constants.py"
spec = importlib.util.spec_from_file_location("altivec_constants", SCRIPT)
altivec_constants = importlib.util.module_from_spec(spec)
spec.loader.exec_module(altivec_constants)

# Retro68's objdump, as the build runs it; a constant from the pool
POOL = """
00000194 <.RB_DiffuseColors_AltiVec>:
 194:\t94 21 ff 40 \tstwu    r1,-192(r1)
 268:\t81 02 00 00 \tlwz     r8,0(r2)
 26c:\t39 28 00 10 \taddi    r9,r8,16
 280:\t7c 80 48 ce \tlvx     v4,0,r9
 2e4:\t7c 03 41 ce \tstvx    v0,r3,r8
"""
# the TOC register written again first, and a vector from the stack
CLEAN = """
00000000 <.S_PaintSamples_AltiVec>:
   0:\t94 21 ff c0 \tstwu    r1,-64(r1)
  10:\t81 62 00 04 \tlwz     r11,4(r2)
  14:\tc0 2b 00 00 \tlfs     f1,0(r11)
  18:\t39 60 00 20 \tli      r11,32
  28:\t7d 41 58 0e \tlvewx   v10,r1,r11
  dc:\t7c 00 50 ce \tlvx     v0,0,r10
"""


class AltiVecConstants(unittest.TestCase):
    def test_a_constant_from_the_pool_is_found(self):
        found = altivec_constants.toc_vector_accesses(POOL)
        self.assertEqual([(f, o) for f, o, _ in found],
                         [(".RB_DiffuseColors_AltiVec", "280"), (".RB_DiffuseColors_AltiVec", "2e4")])

    def test_registers_written_again_are_not(self):
        self.assertEqual(altivec_constants.toc_vector_accesses(CLEAN), [])

    def run_script(self, listing, objects):
        with tempfile.TemporaryDirectory() as work:
            work = Path(work)
            objdump = work / "objdump"
            (work / "listing.txt").write_text(listing)
            # it fails on anything but an object, as the real one does
            objdump.write_text(f"#!/bin/sh\ncase \"$3\" in *.d) exit 1;; esac\ncat '{work / 'listing.txt'}'\n")
            objdump.chmod(objdump.stat().st_mode | stat.S_IEXEC)
            for name in objects:
                path = work / "CMakeFiles/Quake3.dir/code" / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"")
            return subprocess.run([sys.executable, str(SCRIPT), str(objdump), str(work / "CMakeFiles/Quake3.dir")],
                                  capture_output=True, text=True)

    def test_the_build_fails_on_one(self):
        result = self.run_script(POOL, ["renderer/tr_altivec.c.obj"])
        self.assertEqual(result.returncode, 1)
        self.assertIn("tr_altivec.c.obj: .RB_DiffuseColors_AltiVec+0x280: lvx v4,0,r9", result.stderr)

    def test_the_build_passes_clean_objects(self):
        # with CMake's dependency files beside them, which objdump can't read
        result = self.run_script(CLEAN, ["client/snd_altivec.c.obj", "client/snd_altivec.c.obj.d",
                                         "renderer/tr_altivec.c.obj"])
        self.assertEqual((result.returncode, result.stderr), (0, ""))

    def test_the_build_fails_without_the_objects(self):
        result = self.run_script(CLEAN, ["renderer/tr_shade.c.obj"])
        self.assertEqual(result.returncode, 1)
        self.assertIn("no *_altivec.c objects", result.stderr)

    def test_cmake_runs_it_before_makepef(self):
        cmake = (ROOT / "CMakeLists.txt").read_text()
        self.assertIn('"${CMAKE_SOURCE_DIR}/cmake/altivec_constants.py"', cmake)
        self.assertLess(cmake.index("${altivec_check}"), cmake.index('COMMAND "${RETRO68_MAKEPEF}"'))


if __name__ == "__main__":
    unittest.main()
