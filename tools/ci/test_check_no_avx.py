#!/usr/bin/env python3
"""check_no_avx.py fails on a planted AVX2 instruction and passes on baseline code (task 107b)."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_no_avx  # noqa: E402

CC = shutil.which("gcc") or shutil.which("cc")
HAVE = bool(CC and shutil.which("objdump") and shutil.which("python3"))


def compile_to(folder, name, source, flags):
    src = os.path.join(folder, name + ".c")
    with open(src, "w") as f:
        f.write(source)
    subprocess.run([CC, "-c", "-O2"] + flags + [src, "-o", os.path.join(folder, name + ".o")], check=True)


PLAIN = "float f(float a, float b) { return a * b + 1.0f; }\n"
AVX2 = 'void g(void) { __asm__ volatile("vpaddd %ymm1, %ymm2, %ymm3\\n\\tvfmadd231ps %ymm1, %ymm2, %ymm3"); }\n'
SSE4_1 = 'void h(void) { __asm__ volatile("pmulld %xmm1, %xmm2"); }\n'


class CheckNoAvx(unittest.TestCase):
    def test_which_mnemonics_count(self):
        self.assertTrue(check_no_avx.bad("vaddps", "%ymm0,%ymm1,%ymm2"))
        self.assertTrue(check_no_avx.bad("vfmadd231ss", "%xmm0,%xmm1,%xmm2"))
        self.assertTrue(check_no_avx.bad("pmulld", "%xmm1,%xmm2"))
        self.assertTrue(check_no_avx.bad("popcnt", "%rax,%rbx"))
        self.assertFalse(check_no_avx.bad("addps", "%xmm1,%xmm2"))
        self.assertFalse(check_no_avx.bad("mov", "%rax,%rbx"))
        self.assertFalse(check_no_avx.bad("verw", "(%rax)"))

    @unittest.skipUnless(HAVE, "needs gcc and objdump")
    def test_a_baseline_object_passes_and_a_planted_instruction_fails(self):
        with tempfile.TemporaryDirectory() as d:
            compile_to(d, "plain", PLAIN, ["-msse2"])
            self.assertEqual(check_no_avx.main([d]), 0)
            compile_to(d, "planted", AVX2, ["-mavx2", "-mfma"])
            self.assertEqual(check_no_avx.main([d]), 1)
            self.assertEqual(check_no_avx.main([d, "--allow", "planted"]), 0) # run-time dispatched code is skipped

    @unittest.skipUnless(HAVE, "needs gcc and objdump")
    def test_an_sse4_instruction_fails_too(self):
        with tempfile.TemporaryDirectory() as d:
            compile_to(d, "sse4", SSE4_1, ["-msse4.1"])
            self.assertEqual(check_no_avx.main([d]), 1)


if __name__ == "__main__":
    unittest.main()
