#!/usr/bin/env python3
"""The data link (status + OSD) on recordings, against what spike/osd.py reads from them.

    check_datalink.py HDZ_REPLAY

r1-g12: a VTX without a flight controller: status packets only (osd.py: 12), none bad.
osd-kepyur-g33-4s: the VTX on a drone, 28 dB weaker (picture EVM about -13 dB): Betaflight's 30 x 16 grid with
the craft name, laid out on the goggles' 50 x 18 screen; osd.py reads 734 packets from whole-chunk channel estimates, the streaming decoder 655 when this
was written (the front end loses lock for the first second).
"""
import os
import subprocess
import sys

REC = os.path.join(os.environ.get("KEPYUR_HDZ_SPIKE") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "kepyur-hd", "spike"), "rec")


def run(tool, name):
    out = subprocess.run([tool, os.path.join(REC, name + ".cs16"), "--osd", "--offset", "-1.96e6"], capture_output=True, text=True, check=True).stdout.splitlines()
    link = next(l for l in out if l.startswith("link ")).split()
    return int(link[2]), int(link[4]), link[6 : link.index("osd")], " ".join(link[link.index("osd") + 1 :]), [l for l in out if l.startswith("|")]


tool = sys.argv[1]
packets, bad, status, size, rows = run(tool, "r1-g12")
print("r1-g12:", packets, "packets,", bad, "bad, status", " ".join(status), "osd", size)
assert packets >= 12 and bad == 0 and size == "0 x 0", "r1-g12"
assert status[:5] == ["99", "ff", "ff", "ff", "ff"] and status[7:] == ["00", "00", "5c", "00", "aa", "01", "07", "00"], status
packets, bad, status, size, rows = run(tool, "osd-kepyur-g33-4s")
print("osd-kepyur-g33-4s:", packets, "packets,", bad, "bad, status", " ".join(status), "osd", size)
assert packets >= 620 and bad <= 60 and size == "50 x 18" and len(rows) == 18, "osd-kepyur-g33-4s"
assert bytes(int(v, 16) for v in status[1:5]) == b"BTFL", status
# the VTX sends a 30 x 16 grid with the name at column 21: on the goggles' 50 x 18 screen that is column 21 * 427 >> 8 = 35
assert rows[10] == "|" + " " * 35 + "KEPYUR HD" + " " * 6 + "|", rows[10]
assert rows[15].rstrip("| ").endswith("00:00") and rows[15].index("#") == 1 + 38 and all(r == "|" + " " * 50 + "|" for r in rows[:10]), rows
print("datalink ok")
