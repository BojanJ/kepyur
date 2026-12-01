#!/usr/bin/env python3
"""Two antennas (hdz_replay REC.cs16 --b REC-b.cs16): what must hold, on recordings in spike/rec.
  check_antennas.py TOOL
A case whose recording is absent is skipped and says so."""
import os, re, subprocess, sys, tempfile

SPIKE = os.environ.get("KEPYUR_HDZ_SPIKE") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "kepyur-hd", "spike")
rec = lambda name: os.path.join(SPIKE, "rec", name + ".cs16")
R1 = ["--offset", "-1.98e6"]
R2 = ["--offset", "0"]


def run(tool, a, *extra, b=None):
    """(frames, dropped, evm dB, stdout, stderr) of one replay."""
    r = subprocess.run([tool, a, *(["--b", b] if b else []), *extra], capture_output=True, text=True)
    assert r.returncode == 0, (r.returncode, r.stderr)
    m = re.search(r"frames (\d+) locked \d+ .* evm (\S+) dB dropped (\d+)", r.stdout)
    assert m, r.stdout
    return int(m[1]), int(m[3]), float(m[2]), r.stdout, r.stderr


def have(*names):
    missing = [n for n in names if not os.path.exists(rec(n))]
    if missing:
        print("  skipped: no", ", ".join(missing))
    return not missing


def same_twice(tool):  # a wrong sign between the antennas would cancel everything
    if not have("r1-g12"): return
    one = run(tool, rec("r1-g12"), *R1)
    two = run(tool, rec("r1-g12"), *R1, b=rec("r1-g12"))
    print("  one antenna %d frames evm %.1f, the same twice %d frames evm %.1f" % (one[0], one[2], two[0], two[2]))
    assert two[0] == one[0] and abs(two[2] - one[2]) <= 0.5


def dead_b(tool):  # antenna B unplugged: antenna A's picture, no NaN
    if not have("r1-g12"): return
    one = run(tool, rec("r1-g12"), *R1)
    with tempfile.NamedTemporaryFile(suffix=".cs16") as z:
        z.truncate(os.path.getsize(rec("r1-g12")))
        two = run(tool, rec("r1-g12"), *R1, b=z.name)
    print("  one antenna %d frames evm %.1f, with a silent B %d frames evm %.1f" % (one[0], one[2], two[0], two[2]))
    assert two[0] == one[0] and abs(two[2] - one[2]) <= 0.5 and "nan" not in two[3].lower()


def chunks_b(tool):  # any chunking, the same picture streams
    if not have("ab-r2-bench-g30", "ab-r2-bench-g30-b"): return
    with tempfile.TemporaryDirectory() as tmp:
        outs = []
        for i, extra in enumerate(([], ["--chunk", "1000"])):
            out = os.path.join(tmp, "bits%d" % i)
            run(tool, rec("ab-r2-bench-g30"), *R2, "--start", "2", "--seconds", "1", "--bits", out, *extra, b=rec("ab-r2-bench-g30-b"))
            outs.append(open(out, "rb").read())
    print("  %d bytes of picture stream with either chunking" % len(outs[0]))
    assert len(outs[0]) > 0 and outs[0] == outs[1]


def short_b(tool):  # B ends early: stop there and say so
    if not have("r1-g12"): return
    with tempfile.NamedTemporaryFile(suffix=".cs16") as h:
        with open(rec("r1-g12"), "rb") as f:
            h.write(f.read(os.path.getsize(rec("r1-g12")) // 8 * 4))
        h.flush()
        two = run(tool, rec("r1-g12"), *R1, b=h.name)
    print("  half a B file: %d frames, stderr: %s" % (two[0], two[4].strip()))
    assert two[0] > 0 and "shorter" in two[4]


def goal_still(tool):  # spec: >= 236 of 240 (antenna A alone 0, B alone 231)
    if not have("ab-r2-bench-g30", "ab-r2-bench-g30-b"): return
    f, d, evm, _, _ = run(tool, rec("ab-r2-bench-g30"), *R2, "--start", "2", "--seconds", "4", b=rec("ab-r2-bench-g30-b"))
    print("  still: %d frames of 240, %d dropped, evm %.1f dB" % (f, d, evm))
    assert f >= 236 and d <= 2


def goal_moving(tool):  # spec: >= 200 of 300 (antenna A alone ~120, B alone ~95)
    if not have("ab-r2-move-g30", "ab-r2-move-g30-b"): return
    f, d, evm, _, _ = run(tool, rec("ab-r2-move-g30"), *R2, "--start", "5", "--seconds", "5", b=rec("ab-r2-move-g30-b"))
    print("  moving: %d frames of 300, %d dropped, evm %.1f dB" % (f, d, evm))
    assert f >= 200


# ---- Diversity "Best" (hdz_replay --select: AntennaSelect in front of the one-antenna decoder) ----

def switches(err):
    m = re.search(r"select: (\d+) switches", err)
    assert m, err
    return int(m[1])


def best_clean(tool):  # a clean antenna is kept when the other turns louder mid-way (a switch would damage a frame)
    if not have("r1-g12"): return
    import numpy as np
    x = np.fromfile(rec("r1-g12"), np.int16)
    with tempfile.NamedTemporaryFile(suffix=".cs16") as fa, tempfile.NamedTemporaryFile(suffix=".cs16") as fb:
        (x >> 1).tofile(fa.name)   # A: half the amplitude throughout
        y = x.copy()
        y[:len(x) // 4 * 2] >>= 2  # B: a quarter for the first half, then whole (6 dB over A)
        y.tofile(fb.name)
        f, d, evm, _, err = run(tool, fa.name, *R1, "--select", b=fb.name)
    print("  clean A, B louder from half-way: %d frames, %d switches" % (f, switches(err)))
    assert f >= 118 and switches(err) == 0


def best_dead_a(tool):  # A silent: B's picture after one switch
    if not have("r1-g12"): return
    with tempfile.NamedTemporaryFile(suffix=".cs16") as z:
        z.truncate(os.path.getsize(rec("r1-g12")))
        f, d, evm, out, err = run(tool, z.name, *R1, "--select", b=rec("r1-g12"))
    print("  silent A: %d frames, %d switches" % (f, switches(err)))
    assert f >= 115 and switches(err) == 1 and "nan" not in out.lower()


def best_dead_b(tool):  # B silent: A's picture, no switch
    if not have("r1-g12"): return
    one = run(tool, rec("r1-g12"), *R1)
    with tempfile.NamedTemporaryFile(suffix=".cs16") as z:
        z.truncate(os.path.getsize(rec("r1-g12")))
        f, d, evm, out, err = run(tool, rec("r1-g12"), *R1, "--select", b=z.name)
    print("  silent B: %d frames (one antenna %d), %d switches" % (f, one[0], switches(err)))
    assert f >= one[0] - 1 and switches(err) == 0 and "nan" not in out.lower()


def best_still(tool):  # A alone 0, B alone 230 (offset out), the spike 230
    if not have("ab-r2-bench-g30", "ab-r2-bench-g30-b"): return
    f, d, evm, _, err = run(tool, rec("ab-r2-bench-g30"), *R2, "--start", "2", "--seconds", "4", "--select", b=rec("ab-r2-bench-g30-b"))
    print("  still, best: %d frames of 240, %d switches, evm %.1f dB" % (f, switches(err), evm))
    assert f >= 228 and switches(err) <= 2


def best_moving(tool):  # A alone 122, B alone 94, the spike 145 (combined: 209)
    if not have("ab-r2-move-g30", "ab-r2-move-g30-b"): return
    f, d, evm, _, err = run(tool, rec("ab-r2-move-g30"), *R2, "--start", "5", "--seconds", "5", "--select", b=rec("ab-r2-move-g30-b"))
    print("  moving, best: %d frames of 300, %d switches, evm %.1f dB" % (f, switches(err), evm))
    assert f >= 135


if __name__ == "__main__":
    tool = sys.argv[1]
    for case in (same_twice, dead_b, chunks_b, short_b, goal_still, goal_moving,
                 best_clean, best_dead_a, best_dead_b, best_still, best_moving):
        print(case.__name__)
        case(tool)
    print("antennas ok")
