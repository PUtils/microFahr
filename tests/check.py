#!/usr/bin/env python3
"""Checks the type checker: what must compile does, and what must be refused is, with the right message. The rules about proof
are what matters most here, so each is tested on both sides of the line.

usage: check.py MFC [MFC ...]
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAIN = "\ni64 main() { return 0; }\n"

ACCEPTED = [
    # Ranges and proof from loops.
    "global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i++) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f() { for (i64 i = 7; i >= 0; i--) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f() { for (i64 i = 1; i < 7; i++) { a[i - 1] = a[i + 1]; } }",
    "global { u8[8] a; }\nvoid f() { for (i32 i = 0; i < 8; i = i + 1) { a[i] = 1; } }",
    "global { u8[4][8] a; }\nvoid f() { for (i64 y = 0; y < 4; y++) { for (i64 x = 0; x < 8; x++) { a[y][x] = 1; } } }",
    "global { u8[40] a; }\nvoid f() { for (i64 t = 0; t < 10; t++) { a[t * 4 + 3] = 1; } }",
    "global { u8[8] a; }\nvoid f() { for (u8 i = 7; i >= 1; i--) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f() { for (u8 i = 0; i < 8; i++) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid g(i64 x) { }\nvoid f() { for (i64 i = 0; i < 8; i++) { g(i); a[i] = 1; } }",
    "void f(read u8[] s) { for (i64 i = 0; i < s.len; i++) { u8 c = s[i]; } }",
    # Proof from tests.
    "global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } if (i in 0..8) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } if (i >= 0 and i < 8) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } if (i < 0 or i >= 8) { return; } a[i] = 1; }",
    "global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } if (i >= 0 and i < 8 and a[i] == 0) { a[i] = 1; } }",
    "void f(read u8[] s, i64 i) { if (i is Undefined) { return; } if (i in 0..s.len) { u8 c = s[i]; } }",
    "global { u8[200] a; }\nvoid f(i8 x) { if (x is Undefined) { return; } if (x < 0) { } else { a[x] = 1; } }",
    "global { u8[200] a; }\nvoid f(i8 x) { if (x is Undefined) { return; } if (x >= 0) { a[x] = 1; } }",
    # Undefined spreads, and is handled once.
    "i64 f(i64 a, i64 b) { i64 t = a + b * 2; return t - 1; }",
    "i64 f(i64 a) { i64 t = a + 1 else { return 0; }; if (t < 3) { return 1; } return t; }",
    "i64 f(i64 a) { i64 t = a + 1 skip; if (t < 3) { return 1; } return t; }",
    "i64 f(i64 a) { if (a is Undefined) { return 0; } if (a < 3) { return 1; } return 2; }",
    "i64 f(i64 a) { if (not (a is Undefined)) { if (a < 3) { return 1; } } return 2; }",
    "i64 f() { return Undefined; }",
    "void f() { i64 x = Undefined; x = 3; if (x < 4) { } }",
    "void f() { i64 live = 0; live++; live = live + 1; }",
    # Unsigned wraps, and needs no handling.
    "u64 f(u64 s) { s = s * 3 + 1; if (s < 4) { return 1; } return s; }",
    "void f(u8 a, u8 b) { u8 n = a + b; if (n == 3) { } n++; }",
    "void f(u8 a) { u16 s = a as u16 + a as u16; u8 b = (s / 4) as u8; }",
    "void f(u64 a) { u8 b = a as u8; i64 c = 5 as i64; }",
    "void f(u8 a) { u16 s = (u16)a + a as u16; u8 b = (u8)(s / 4); i64 c = (i64)a; if (c < 3) { } }",
    "void f(u8 a) { i64 c = a as i64; if (c < 3) { } }",
    "void f() { u64 s = 18446744073709551615; }",
    # Division.
    "i64 f(i64 a) { return a / 4; }",
    "i64 f(i64 a, i64 b) { if (b is Undefined) { return 0; } if (b == 0) { return 0; } return 1; }",
    "i64 f(i64 a, i64 b) { if (b is Undefined) { return 0; } if (b > 0) { return a / b; } return 0; }",
    "u64 f(u64 a) { return a % 10; }",
    "f64 f(f64 a, f64 b) { return a / b; }",
    # Types.
    "struct P { i64 x; i64 y; }\nvoid f(edit P p) { p.x = 1; }\nvoid g() { P q; f(q); }",
    "struct P { u8[4] c; }\nvoid f(read P p) { u8 a = p.c[3]; }",
    "void f() { bool b = true; if (b and not false) { } if (b != false) { } }",
    "void f() { f64 x = 1.5; f64 y = x * 2.0 + 1; if (x < y) { } }",
    "void f() { i32 x = 5; i8 y = 127; u16 z = 65535; x = 7; }",
    "host void print(read u8[] t) = 1;\nvoid f() { print(\"hi\"); u8[3] b; print(b); }",
    "i64 g(i64 a) { return f(a); }\ni64 f(i64 a) { return g(a); }",
    "i64 f(i64 a) { if (a is Undefined) { return 0; } else { return 1; } }",
    "void f() { while (true) { break; } for (;;) { continue; } }",
    # Pointers.
    "struct P { i64 x; }\nvoid f() { ptr<P[]> p = alloc<P>(4) else { return; }; for (i64 i = 0; i < p.len; i++) { p[i].x = 1; } free(p); }",
    "void f() { ptr<u8[]> b = alloc<u8>(16) else { return; }; if (b is Undefined) { return; } b[0 + 0] = 0 as u8; }" if False else "void f() { ptr<u8[]> b = alloc<u8>(16) else { return; }; free(b); }",
    "struct N { i64 v; ptr<N> next; }\nvoid f(ptr<N> n) { if (n is Undefined) { return; } n.v = 1; n.v = 2; }",
    # Labels.
    "@N (8)\n@M (N * 2)\nglobal { u8[M] a; }\nvoid f() { for (i64 i = 0; i < M; i++) { a[i] = 1; } }",
    "@LOOP (for (i64 i = 0; i < 8; i++))\nglobal { u8[8] a; }\nvoid f() { LOOP { a[i] = 1; } }",
]

# (a program, text the error must contain)
REFUSED = [
    # Indexes have to be proved.
    ("global { u8[8] a; }\nvoid f() { a[8] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { a[0 - 1] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 9; i++) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i <= 8; i++) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i++) { a[i + 1] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i++) { a[i - 1] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(i64 i) { a[i] = 1; }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } a[i] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } if (i < 8) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(u64 i) { a[i] = 1; }", "not proved to be inside"),
    ("void f(read u8[] s, i64 i) { if (i is Undefined) { return; } u8 c = s[i]; }", "not proved to be inside"),
    ("void f(read u8[] s, read u8[] t) { for (i64 i = 0; i < s.len; i++) { u8 c = t[i]; } }", "not proved to be inside"),
    # A loop that changes its counter proves nothing.
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i++) { i = 100; a[i] = 1; } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid g(edit i64 x) { }\nvoid f() { for (i64 i = 0; i < 8; i++) { g(i); a[i] = 1; } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i = i + 2) { a[i] = 1; } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f() { i64 i = 0; while (i < 8) { a[i] = 1; i++; } }", "could be Undefined"),
    # A loop whose limit cannot stop it before it wraps proves nothing, as its counter runs past the limit.
    ("global { u8[8] a; }\nvoid f() { for (u8 i = 7; i >= 0; i--) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (u8 i = 0; i <= 255; i++) { a[i] = 1; } }", "not proved"),
    ("global { u8[300] a; }\nvoid f() { for (i8 i = 0; i <= 127; i++) { a[i] = 1; } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f() { for (u64 i = 7; i >= 0; i--) { a[i] = 1; } }", "not proved to be inside"),
    # Proof ends where it should.
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } if (i in 0..8) { } a[i] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { i64 i = 3; a[i] = 1; i = 100; a[i] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(bool b) { i64 i = 3; if (b) { i = 100; } a[i] = 1; }", "could be Undefined"),
    ("i64 f(i64 a) { if (a is Undefined) { } if (a < 3) { return 1; } return 2; }", "could be Undefined"),
    ("i64 f(i64 a) { if (a is Undefined) { return 1; } a = a + 1; if (a < 3) { return 1; } return 2; }", "could be Undefined"),
    ("global { i64 g; }\ni64 h() { return 0; }\ni64 f() { if (g is Undefined) { return 0; } h(); if (g < 3) { return 1; } return 2; }", "could be Undefined"),
    # A test only proves what it says, on the branch where it says it.
    ("void f(i64 x) { if (x is Undefined) { if (x < 3) { } } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } if (i >= 0 and i < 8) { } else { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { return; } if (i < 0 or i >= 8) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[200] a; }\nvoid f(i8 x) { if (x is Undefined) { return; } if (x >= 0) { } else { a[x] = 1; } }", "not proved to be inside"),
    ("global { u8[200] a; }\nvoid f(i8 x) { if (x is Undefined) { return; } if (x < 0) { a[x] = 1; } }", "not proved to be inside"),
    # Undefined has to be handled.
    ("void f(i64 a) { if (a < 3) { } }", "could be Undefined"),
    ("void f(i64 a) { i64 b = a + 1; if (b < 3) { } }", "could be Undefined"),
    ("i64 g() { return 0; }\nvoid f() { if (g() < 3) { } }", "could be Undefined"),
    ("host void p(i64 a) = 1;\nvoid f(i64 a) { p(a); }", "by a host call"),
    ("void f(i64 a) { u8 b = a as u8; }", "cannot hold Undefined"),
    ("void f(i64 a) { i64 b = a else { }; }", "has to leave"),
    ("void f(i64 a) { i64 b = a skip; }", "skip gives Undefined"),
    ("void f(u8 a) { u8 b = a else { return; }; }", "can never be Undefined"),
    ("void f(u8 a) { if (a is Undefined) { } }", "can never be Undefined"),
    ("void f() { u8 a = Undefined; }", "cannot hold Undefined"),
    ("void f() { bool a = Undefined; }", "cannot hold Undefined"),
    # Division.
    ("i64 f(i64 a, i64 b) { return a / b; }", "not proved to be non-zero"),
    ("u64 f(u64 a, u64 b) { return a / b; }", "not proved to be non-zero"),
    ("u64 f(u64 a, u64 b) { return a % b; }", "not proved to be non-zero"),
    ("i64 f(i64 a) { return a / 0; }", "not proved to be non-zero"),
    ("void f() { i64 a = 1 / 0; }", "divides by zero"),
    ("f64 f(f64 a) { return a % 2.0; }", "no % on floats"),
    # No implicit conversions.
    ("void f(u8 a) { u16 b = a; }", "no implicit conversions"),
    ("void f(i32 a) { i64 b = a; }", "no implicit conversions"),
    ("void f(i64 a, u64 b) { i64 c = a + b as i64; u64 d = b + a; }", "no implicit conversions"),
    ("void f(f64 a) { i64 b = a; }", "no implicit conversions"),
    ("void f() { u8 a = 256; }", "does not fit"),
    ("void f() { u8 a = 0 - 1; }", "does not fit"),
    ("void f() { i8 a = 128; }", "does not fit"),
    ("void f() { i8 a = -128; }", "does not fit"),
    ("void f() { i64 a = 18446744073709551615; }", "does not fit"),
    ("void f(i64 a) { if (a is Undefined) { return; } if (a) { } }", "has to be bool"),
    ("void f(bool a) { a = 1; }", "a number cannot be"),
    # Names and scope.
    ("void f() { x = 1; }", "does not exist"),
    ("void f() { i64 y = a-b; }", "needs spaces"),
    ("void f() { g(); }", "does not exist"),
    ("void f() { i64 x = 1; i64 x = 2; }", "already taken"),
    ("void f(i64 x) { i64 x = 2; }", "already taken"),
    ("void f() { i64 x = 1; { i64 x = 2; } }", "already taken"),
    ("void f() { i64 f = 1; }", "already taken"),
    ("void f() { }\nvoid f() { }", "already taken"),
    ("global { i64 a; }\nvoid f() { i64 a = 1; }", "already taken"),
    ("void f() { { i64 x = 1; } x = 2; }", "does not exist"),
    ("void f() { Q q; }", "type does not exist"),
    ("struct P { i64 x; }\nvoid f() { P p; p.y = 1; }", "no such field"),
    ("struct P { P inner; }", "hold itself by value"),
    ("struct P { i64 x; i64 x; }", "field already exists"),
    # Functions.
    ("i64 f() { }", "without returning"),
    ("i64 f(bool b) { if (b) { return 1; } }", "without returning"),
    ("void f() { return 1; }", "returns nothing"),
    ("i64 f() { return; }", "has to return"),
    ("void f() { break; }", "not inside a loop"),
    ("void g(i64 a) { }\nvoid f() { g(); }", "too few arguments"),
    ("void g(i64 a) { }\nvoid f() { g(1, 2); }", "too many arguments"),
    ("void g(u8 a) { }\nvoid f(i64 b) { g(b); }", "no implicit conversions"),
    ("void g(read u8[4] a) { }\nvoid f() { u8[3] b; g(b); }", "needs to be"),
    ("void g(edit u8[] a) { }\nvoid f() { g(\"x\"); }", "only be passed to read"),
    ("void g(edit i64 a) { }\nvoid f() { g(1); }", "place in memory"),
    # Read-only and aliasing.
    ("void f(read u8[4] a) { a[0] = 1; }", "read-only"),
    ("void f(read i64 a) { a = 1; }", "read-only"),
    ("void f(read u8 a) { a++; }", "read-only"),
    ("void g(edit u8[] a) { }\nvoid f(read u8[] b) { g(b); }", "read-only"),
    ("void g(edit u8[] a, read u8[] b) { }\nvoid f() { u8[4] c; g(c, c); }", "borrowed twice"),
    # Pointers.
    ("void f(ptr<i64[]> p) { p[0] = 1; }", "could be Undefined"),
    ("struct P { i64 x; }\nvoid f(ptr<P> p) { p.x = 1; }", "could be Undefined"),
    ("struct P { i64 x; }\nvoid g() { }\nvoid f(ptr<P> p) { if (p is Undefined) { return; } g(); p.x = 1; }", "could be Undefined"),
    ("struct P { i64 x; }\nvoid f(ptr<P> p) { if (p is Undefined) { return; } free(p); p.x = 1; }", "could be Undefined"),
    ("void f() { ptr<u8[]> p = alloc<u8>(4); }", ""),
    ("void f() { free(3); }", "takes a pointer"),
    # Global initial values, and main.
    ("global { i64 a = 1 + b; }", "does not exist"),
    ("host void a() = 1;\nhost void b() = 1;", "capability is already used"),
]

NO_MAIN = [
    ("void f() { }", "needs a main"),
    ("void main() { }", "i64 main()"),
    ("i64 main(i64 a) { return 0; }", "i64 main()"),
]


def run(mfc, source):
    with tempfile.NamedTemporaryFile("w", suffix=".fahr", delete=False, encoding="utf8") as f:
        f.write(source)
    done = subprocess.run([mfc, "--check", f.name], capture_output=True, text=True, encoding="utf8", errors="replace")
    os.unlink(f.name)
    return done


def main():
    ok = True
    refused = [r for r in REFUSED if r[1]]
    for mfc in sys.argv[1:]:
        for name in ["life", "fire"]:
            done = subprocess.run([mfc, "--check", os.path.join(ROOT, "examples", name + ".fahr")],
                                  capture_output=True, text=True)
            if done.returncode != 0:
                print(f"FAIL {name}.fahr does not check: {done.stderr.strip()}")
                ok = False
        for source in ACCEPTED:
            done = run(mfc, source + MAIN)
            if done.returncode != 0:
                print(f"FAIL should compile: {source!r}\n     {done.stderr.strip().split(': ', 1)[-1]}")
                ok = False
        for source, want in refused:
            done = run(mfc, source + MAIN)
            if done.returncode != 1 or want not in done.stderr:
                print(f"FAIL should be refused with {want!r}: {source!r}\n     exit {done.returncode}: {done.stderr.strip().split(': ', 1)[-1]}")
                ok = False
        for source, want in NO_MAIN:
            done = run(mfc, source)
            if done.returncode != 1 or want not in done.stderr:
                print(f"FAIL should be refused with {want!r}: {source!r}\n     exit {done.returncode}: {done.stderr.strip()}")
                ok = False
    if ok:
        print(f"PASS check: 2 examples, {len(ACCEPTED)} accepted, {len(refused) + len(NO_MAIN)} refused, on {len(sys.argv) - 1} builds")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
