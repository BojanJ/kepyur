#!/usr/bin/env python3
"""Block decoder against the Python reference (spike/out/ref, from spike/export_ref.py).

    check_blocks.py coef HDZ_REPLAY    coefficients of frame 0, byte for byte
"""
import os
import subprocess
import sys
import tempfile

REF = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "spike", "out", "ref")
NAMES = ["r1-g12", "colours", "gratings-22", "edges-05", "levels-10"]


def coef(tool):
    bad = 0
    with tempfile.TemporaryDirectory() as tmp:
        for name in NAMES:
            prefix = os.path.join(tmp, name)
            subprocess.run([tool, "--coef-from-bits", os.path.join(REF, name + ".cells"), "0", prefix], check=True)
            for ext in (".lcoef", ".ccoef"):
                same = open(prefix + ext, "rb").read() == open(os.path.join(REF, name + ext), "rb").read()
                print(f"{name}{ext}: {'same' if same else 'DIFFERENT'}")
                bad += not same
    return bad == 0


if __name__ == "__main__":
    sys.exit(0 if {"coef": coef}[sys.argv[1]](*sys.argv[2:]) else 1)
