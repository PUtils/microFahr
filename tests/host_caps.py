#!/usr/bin/env python3
"""The runner's own capabilities, end to end: tests/caps.nfahr asks for entropy (6), the monotonic and wall
clocks (7, 8) and the command-line arguments (9). nfas assembles it, this packs the bytecode onto a copy of the
runner the way mfc does, and runs it. A program that reads its first argument back to stdout proves 9 carries
the count, each length and each argument's bytes; its exit status proves the clocks answer and do not go
backwards; and a run with no arguments proves the count is 0. The runner offers all four, so none is refused.

usage: host_caps.py nfas mfrun
"""
import os
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAGIC = b"MFAHRBIN"


def pack(mfrun, bytecode, out):
    """A program is the runner, the bytecode, its length in 8 bytes low ones first, and the word mfrun looks for."""
    with open(mfrun, "rb") as f:
        runner = f.read()
    with open(out, "wb") as f:
        f.write(runner)
        f.write(bytecode)
        f.write(struct.pack("<Q", len(bytecode)))
        f.write(MAGIC)
    os.chmod(out, 0o755)


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip())
        return 2
    nfas, mfrun = sys.argv[1], sys.argv[2]
    src = os.path.join(ROOT, "tests", "caps.nfahr")
    bad = []
    with tempfile.TemporaryDirectory() as d:
        nfb = os.path.join(d, "caps.nfb")
        subprocess.run([nfas, src, "-o", nfb], check=True)
        with open(nfb, "rb") as f:
            bytecode = f.read()
        prog = os.path.join(d, "caps")
        pack(mfrun, bytecode, prog)

        # The program reads its first argument back to stdout and ends with 0.
        for arg in ("hello", "a longer argument with spaces", "x"):
            r = subprocess.run([prog, arg], capture_output=True)
            if r.returncode != 0:
                bad.append(f"{arg!r}: exit {r.returncode}, not 0")
            elif r.stdout != arg.encode():
                bad.append(f"{arg!r}: printed {r.stdout!r}")

        # With no argument the count is 0, so the program finds fewer than it needs and ends with 1.
        r = subprocess.run([prog], capture_output=True)
        if r.returncode != 1:
            bad.append(f"no arguments: exit {r.returncode}, not 1")

    if bad:
        print("FAIL host caps:\n  " + "\n  ".join(bad))
        return 1
    print("PASS host caps: entropy, both clocks and the arguments")
    return 0


if __name__ == "__main__":
    sys.exit(main())
