#!/usr/bin/env python3
"""The file capability (10), end to end: tests/fswrite.nfahr writes standard input to the file its first
argument names, and tests/fsread.nfahr prints that file. nfas assembles them, this packs each onto a copy
of the runner the way mfc does, and runs them with MFRUN_FS_ROOT set to a scratch directory. A round trip
proves open, write, read and close carry bytes to the real filesystem and back. Two more runs prove the
sandbox: with no MFRUN_FS_ROOT the runner refuses the capability, so nothing is written; and a path that
climbs out with ".." is denied, so nothing is written outside the root.

usage: host_fs.py nfas mfrun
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


def assemble(nfas, name, d):
    """Assemble tests/<name>.nfahr and pack it onto the runner; return the runnable program's path."""
    src = os.path.join(ROOT, "tests", name + ".nfahr")
    nfb = os.path.join(d, name + ".nfb")
    subprocess.run([nfas, src, "-o", nfb], check=True)
    with open(nfb, "rb") as f:
        bytecode = f.read()
    prog = os.path.join(d, name)
    pack(mfrun, bytecode, prog)
    return prog


def main():
    global mfrun
    if len(sys.argv) != 3:
        print(__doc__.strip())
        return 2
    nfas, mfrun = sys.argv[1], sys.argv[2]
    bad = []
    with tempfile.TemporaryDirectory() as d:
        writer = assemble(nfas, "fswrite", d)
        reader = assemble(nfas, "fsread", d)
        root = os.path.join(d, "sandbox")
        os.mkdir(root)
        here = dict(os.environ, MFRUN_FS_ROOT=root)
        payload = b"hello, file capability\n"

        # Write stdin to sandbox/hello.txt, then read it back.
        r = subprocess.run([writer, "hello.txt"], input=payload, capture_output=True, env=here)
        if r.returncode != 0:
            bad.append(f"write: exit {r.returncode}, not 0 ({r.stderr!r})")
        else:
            try:
                with open(os.path.join(root, "hello.txt"), "rb") as f:
                    got = f.read()
                if got != payload:
                    bad.append(f"write: file holds {got!r}, not {payload!r}")
            except OSError as e:
                bad.append(f"write: no file ({e})")

        r = subprocess.run([reader, "hello.txt"], capture_output=True, env=here)
        if r.returncode != 0:
            bad.append(f"read: exit {r.returncode}, not 0 ({r.stderr!r})")
        elif r.stdout != payload:
            bad.append(f"read: printed {r.stdout!r}, not {payload!r}")

        # With no grant the runner refuses the capability: the program does not run, nothing is written.
        off = dict(os.environ)
        off.pop("MFRUN_FS_ROOT", None)
        r = subprocess.run([writer, "denied.txt"], input=payload, capture_output=True, env=off)
        if r.returncode == 0:
            bad.append("gating: a run with no MFRUN_FS_ROOT ended with 0, so the capability was not refused")
        if os.path.exists(os.path.join(root, "denied.txt")):
            bad.append("gating: denied.txt was written without a grant")

        # A path that climbs out of the root is denied, so nothing is written outside it.
        r = subprocess.run([writer, "../escape.txt"], input=payload, capture_output=True, env=here)
        if r.returncode == 0:
            bad.append("sandbox: writing ../escape.txt ended with 0, so the escape was not denied")
        if os.path.exists(os.path.join(d, "escape.txt")):
            bad.append("sandbox: escape.txt was written outside the root")

    if bad:
        print("FAIL host_fs:\n  " + "\n  ".join(bad))
        return 1
    print("PASS host_fs: open, write, read and close carry bytes; the sandbox refuses and confines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
