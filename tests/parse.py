#!/usr/bin/env python3
"""Checks the parser: the example programs parse, expressions group as the language says, and what must
be refused is refused, with the right message.

usage: parse.py MFC [MFC ...]
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (source of an expression, how it must group)
GROUPING = [
    ("a + b * c", "(+ a (* b c))"),
    ("a * b + c", "(+ (* a b) c)"),
    ("a - b - c", "(- (- a b) c)"),
    ("a + b as u16", "(+ a (as b (type u16)))"),
    ("-a as u8", "(as (- a) (type u8))"),
    ("(u8)a", "(as a (type u8))"),
    ("a as u8 * b", "(* (as a (type u8)) b)"),
    ("*p + 1", "(+ (deref p) 1)"),
    ("ptr p + 1", "(+ (deref p) 1)"),
    ("&a", "(addr a)"),
    ("adr a[1]", "(addr (index a 1))"),
    ("a * *p", "(* a (deref p))"),
    ("a & b", "(and a b)"),
    ("a & &b", "(and a (addr b))"),
    ("(u8)(a + b) * 2", "(* (as (+ a b) (type u8)) 2)"),
    ("(u8)a + b", "(+ (as a (type u8)) b)"),
    ("(i64)-1", "(as (- 1) (type i64))"),
    ("(u16)(u8)a", "(as (as a (type u8)) (type u16))"),
    ("(a) + 1", "(+ a 1)"),
    ("a & b == c", "(and a (== b c))"),
    ("a | b & c", "(or a (and b c))"),
    ("!a == b", "(not (== a b))"),
    ("x-1", "(- x 1)"),
    ("my-value", "my-value"),
    ("a - b", "(- a b)"),
    ("my_value2", "my_value2"),
    ("not a == b", "(not (== a b))"),
    ("a and b or c and d", "(or (and a b) (and c d))"),
    ("a is Undefined", "(is-undefined a)"),
    ("a in 0..w", "(in a 0 w)"),
    ("a[1][2].x", "(member (index (index a 1) 2) x)"),
    ("f(a, g(b)) + 1", "(+ (call f a (call g b)) 1)"),
    ("(a + b) * c", "(* (+ a b) c)"),
    ("0x10 + 'a' + '\\n'", "(+ (+ 16 97) 10)"),
    ("alloc<u8>(n * 2)", "(alloc (type u8) (* n 2))"),
    ("alloc<Node>(1)", "(alloc (type Node) 1)"),
]

# (a whole file, text the error must contain)
REFUSED = [
    ("gc i64 main() { ret 0; }", "only has manual allocation"),
    ("ngc i64 main() { ret 0; }", "only has manual allocation"),
    ("global { gc i64 x; }", "only has manual allocation"),
    ("global { ngc i64 x; }", "only has manual allocation"),
    ("global { } global { }", "one global block"),
    ("void f(u8[] a) { }", "only a read or edit parameter"),
    ("void f() { x = alloc(3); }", "expected < here"),
    ("int main() { ret 0; }", "types state their width"),
    ("long f() { ret 0; }", "types state their width"),
    ("void f(u8[] a) { }", "only a read or edit parameter"),
    ("void f() { u8[] a; }", "only a read or edit parameter"),
    ("void f() { for i in 0..3 { } }", "expected ( here"),
    ("void f() { if a { } }", "expected ( here"),
    ("void f() { if (a) x = 1; }", "expected { here"),
    ("void f() { x + 1; }", "never used"),
    ("void f() { if (a < b < c) { } }", "do not chain"),
    ("void f() { if (a is 3) { } }", "expected Undefined"),
    ("void f() { ", "does not end"),
    ("void f() { x = 1 }", "expected ; here"),
    ("/* never closed", "does not end"),
    ("void f() { x = 'ab'; }", "holds one byte"),
    ("void f() { x = ''; }", "holds one byte"),
    ('void f() { p("no end); }', "does not end on its line"),
    ("void f() { x = 18446744073709551616; }", "does not fit in 64 bits"),
    ("void f() { x = 12ab; }", "cannot run into a name"),
    ("void f() { x = '\\q'; }", "escape does not exist"),
    ("void f() { x = 1 $ 2; }", "means nothing here"),
    ("i64 f() { return 0; }", "written ret"),
    ("void f() { ptr u8 x; }", "written after"),
    ("void f() { u8[] x; }", "only a read or edit parameter"),
    ("i64? f() { ret 0; }", "there is no ?"),
    ("void f() { u8? p; }", "there is no ?"),
    ("void f() { x = a ^ b; }", "no bitwise"),
    ("void f() { x = a << 1; }", "no bitwise"),
    ("void f() { x = a >> 1; }", "no bitwise"),
    ("void f() { x = i++; }", "whole statements"),
    ("void f() { a[i++] = 1; }", "whole statements"),
    ("void f() { i64 caf\u00e9 = 1; }", "English letters"),
    ("void f() { i64 \u043f\u0440\u0438\u0432\u0435\u0442 = 1; }", "English letters"),
    ("@\u00e9 (1)", "name after @"),
]


# (a whole file, text the tree must contain)
LABELS = [
    ("@W (16)\nvoid f() { x = W + 1; }", "(+ 16 1)"),
    ("@W (16)\n@AREA (W * 2)\nvoid f() { x = AREA; }", "(* 16 2)"),
    ("@SUM (1 + 2)\nvoid f() { x = SUM * 3; }", "(* (+ 1 2) 3)"),
    ("@LOOP5 (for (i32 i = 0; i < 5; i = i + 1))\nvoid f() { LOOP5 { x = i; } }", "(for (var (type i32) i 0 _) (< i 5) (= i (+ i 1) _)"),
    ("void f() { for (i64 i = 0; i < 5; i++) { } }", "(for (var (type i64) i 0 _) (< i 5) (postfix++ i)"),
    ("void f() { i64 *p; i64 ptr q; u8[] *r; i64 **s; }", "(var (type ptr (type i64)) p _ _) (var (type ptr (type i64)) q _ _) (var (type ptr (type u8 [])) r _ _) (var (type ptr (type ptr (type i64))) s _ _)"),
    ("void f() { *p = 1; }", "(= (deref p) 1 _)"),
    ("void f() { for (;;) { } }", "(for _ _ _ (block))"),
    ("void f() { ++i; i++; --i; i--; }", "(block (prefix++ i) (postfix++ i) (prefix-- i) (postfix-- i))"),
    ("void f() { a[1]++; }", "(postfix++ (index a 1))"),
    ("@NOTHING ()\nvoid f() { x = NOTHING 1; }", "(= x 1 _)"),
    ("@W (16) // a comment\nvoid f() { x = W; }", "(= x 16 _)"),
    ('@N ("hi")\nvoid f() { p(N); }', "(call p (string 2))"),
    ("@SET (x = 1;)\nvoid f() { SET }", "(= x 1 _)"),
    ("@DECL (i64 y = 2;)\nvoid f() { DECL }", "(var (type i64) y 2 _)"),
    ("@LONG (\n  1 +\n  2\n)\nvoid f() { x = LONG * 3; }", "(* (+ 1 2) 3)"),
    ("@CALL (g(1, (2)))\nvoid f() { x = CALL; }", "(call g 1 2)"),
]

# Labels that must be refused, in the same form as REFUSED.
LABEL_REFUSED = [
    ("@if (1)", "name of part of the language"),
    ("@i64 (1)", "name of part of the language"),
    ("@alloc (1)", "name of part of the language"),
    ("@free (1)", "name of part of the language"),
    ("@int (1)", "name of part of the language"),
    ("@W (1)\n@W (2)", "already exists"),
    ("void f() { x = W; }\n@W (2)", "already used above"),
    ("void W() { }\n@W (2)", "already used above"),
    ("@W (2)\nvoid W() { }", "taken by a label"),
    ("@W (2)\ni64 g(i64 W) { ret 0; }", "taken by a label"),
    ("@W (2)\nstruct W { i64 x; }", "taken by a label"),
    ("@W (2)\nglobal { i64 W; }", "taken by a label"),
    ("@W (2)\nvoid f() { i64 W = 1; }", "taken by a label"),
    ("@W (2)\nhost void W() = 1;", "taken by a label"),
    ("@print (2)\nhost void print(read u8[] t) = 1;", "taken by a label"),
    ("@main (2)\ni64 main() { ret 0; }", "taken by a label"),
    ("void f() { } @W (2)", "starts its own line"),
    ("@ (1)", "name after @"),
    ("@2x (1)", "name after @"),
    ("@A (B)\n@B (A)\nvoid f() { x = A; }", "already used above"),
    ("@A (B)\nvoid A() { }", "taken by a label"),
    ("@W 16", "goes in parentheses"),
    ("@W", "goes in parentheses"),
    ("@W (1", "does not end"),
    ("@W (1) 2", "nothing can follow"),
    ("const i64 W = 1;", "MicroFahr has labels"),
]


def run(mfc, source):
    with tempfile.NamedTemporaryFile("w", suffix=".mfahr", delete=False, encoding="utf8") as f:
        f.write(source)
    done = subprocess.run([mfc, "--dump", f.name], capture_output=True, text=True, encoding="utf8", errors="replace")
    os.unlink(f.name)
    return done


def main():
    ok = True
    for mfc in sys.argv[1:]:
        for name in ["life", "fire"]:
            done = subprocess.run([mfc, "--dump", os.path.join(ROOT, "examples", name + ".mfahr")],
                                  capture_output=True, text=True)
            if done.returncode != 0 or "(program" not in done.stdout:
                print(f"FAIL {name}.mfahr does not parse: {done.stderr.strip()}")
                ok = False
        for source, want in GROUPING:
            done = run(mfc, f"struct Node {{ i64 v; }} void f() {{ x = {source}; }}")
            expect = f"(= x {want} _)"
            if expect not in done.stdout:
                print(f"FAIL {source!r}: wanted {expect}, got {done.stdout.strip()} {done.stderr.strip()}")
                ok = False
        for source, want in LABELS:
            done = run(mfc, source)
            if done.returncode != 0 or want not in done.stdout:
                print(f"FAIL {source!r}: wanted {want}, got {done.stdout.strip()} {done.stderr.strip()}")
                ok = False
        for source, want in REFUSED + LABEL_REFUSED:
            done = run(mfc, source)
            if done.returncode != 1 or want not in done.stderr:
                print(f"FAIL {source!r} should be refused with {want!r}: exit {done.returncode}, {done.stderr.strip()}")
                ok = False
    if ok:
        print(f"PASS parse: 2 examples, {len(GROUPING)} groupings, {len(LABELS)} labels, {len(REFUSED) + len(LABEL_REFUSED)} refusals, on {len(sys.argv) - 1} builds")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
