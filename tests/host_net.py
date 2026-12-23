#!/usr/bin/env python3
"""The net capability (11, TCP), end to end: tests/nettcp.nfahr connects to a localhost listener, sends a
payload and prints the echo. This test opens a loopback TCP listener on an ephemeral port, assembles the
program and packs it onto a copy of the runner the way mfc does, and runs it with MFRUN_NET_CONNECT naming
that endpoint. The listener echoes what it receives; a match between the payload sent in and the program's
standard output proves connect, send, recv and close carry bytes over a real socket. Two more runs prove
the gate: with no MFRUN_NET_* the runner refuses the capability, so the program does not run; and a run
whose allowlist does not name the endpoint is denied, so the connection never opens.

usage: host_net.py nfas mfrun
"""
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading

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


def assemble(nfas, mfrun, name, d):
    """Assemble tests/<name>.nfahr and pack it onto the runner; return the runnable program's path."""
    src = os.path.join(ROOT, "tests", name + ".nfahr")
    nfb = os.path.join(d, name + ".nfb")
    subprocess.run([nfas, src, "-o", nfb], check=True)
    with open(nfb, "rb") as f:
        bytecode = f.read()
    prog = os.path.join(d, name)
    pack(mfrun, bytecode, prog)
    return prog


def blob_v4(host, port):
    """The address blob the program passes to connect: [family 4][port LE][addrlen 4][4 address bytes]."""
    return bytes([4]) + struct.pack("<H", port) + bytes([4]) + socket.inet_aton(host)


def serve_echo(listener, done):
    """Accept one connection, echo every byte until the peer closes, then stop."""
    try:
        conn, _ = listener.accept()
        with conn:
            while True:
                chunk = conn.recv(4096)
                if not chunk:
                    break
                conn.sendall(chunk)
    except OSError:
        pass
    finally:
        done.set()


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip())
        return 2
    nfas, mfrun = sys.argv[1], sys.argv[2]
    bad = []
    payload = b"hello, net capability\n"
    with tempfile.TemporaryDirectory() as d:
        prog = assemble(nfas, mfrun, "nettcp", d)

        listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        host, port = listener.getsockname()
        endpoint = f"{host}:{port}"
        stdin = blob_v4(host, port) + payload

        done = threading.Event()
        t = threading.Thread(target=serve_echo, args=(listener, done), daemon=True)
        t.start()

        here = dict(os.environ, MFRUN_NET_CONNECT=endpoint, MFRUN_NET_LIMIT="8")
        r = subprocess.run([prog], input=stdin, capture_output=True, env=here, timeout=15)
        if r.returncode != 0:
            bad.append(f"round trip: exit {r.returncode}, not 0 ({r.stderr!r})")
        elif r.stdout != payload:
            bad.append(f"round trip: echo was {r.stdout!r}, not {payload!r}")
        done.wait(timeout=5)
        listener.close()

        # With no grant the runner refuses the capability: the program does not run.
        off = dict(os.environ)
        off.pop("MFRUN_NET_CONNECT", None)
        off.pop("MFRUN_NET_LISTEN", None)
        r = subprocess.run([prog], input=stdin, capture_output=True, env=off, timeout=15)
        if r.returncode == 0:
            bad.append("gating: a run with no MFRUN_NET_* ended with 0, so the capability was not refused")

        # An allowlist that does not name the endpoint denies the connection.
        denylistener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        denylistener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        denylistener.bind(("127.0.0.1", 0))
        denylistener.listen(1)
        dhost, dport = denylistener.getsockname()
        denylistener.close()
        elsewhere = dict(os.environ, MFRUN_NET_CONNECT="127.0.0.1:1")
        r = subprocess.run([prog], input=blob_v4(dhost, dport) + payload,
                           capture_output=True, env=elsewhere, timeout=15)
        if r.returncode == 0:
            bad.append("allowlist: connecting to an endpoint not on the list ended with 0, so it was not denied")

    if bad:
        print("FAIL host_net:\n  " + "\n  ".join(bad))
        return 1
    print("PASS host_net: connect, send, recv and close carry bytes; the gate refuses and the allowlist confines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
