#!/usr/bin/env python3
"""Compiles programs to nanoFahr and runs them. Life has to match the version compiled by hand. Arithmetic and conversions at the edges of every type
have to match the model below, which is written from the reference and shares nothing with the generator. A missing nanoFahr is a failure, not a skip.

usage: gen.py mfc [mfc_asan]     NANOFAHR names nanoFahr's build directory, by default ../nanoFahr/build
"""
import glob
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NF = os.environ.get("NANOFAHR", os.path.join(ROOT, "..", "nanoFahr", "build"))
PASSED = 77

SIGNED = {"i8": 8, "i16": 16, "i32": 32, "i64": 64}
UNSIGNED = {"u8": 8, "u16": 16, "u32": 32, "u64": 64}


def most(t):
    return 2 ** (SIGNED[t] - 1) - 1


def fit(t, v):
    """A signed value: None is Undefined. The lowest value of each type is reserved for it."""
    if v is None or abs(v) > most(t):
        return None
    return v


def wrap(t, v):
    return v % 2 ** UNSIGNED[t]


def trunc_div(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


def model(t, op, a, b):
    if t in UNSIGNED:
        if op == "+": return wrap(t, a + b)
        if op == "-": return wrap(t, a - b)
        if op == "*": return wrap(t, a * b)
        if op == "/": return a // b
        return a % b
    if a is None or b is None:
        return None
    if op == "+": return fit(t, a + b)
    if op == "-": return fit(t, a - b)
    if op == "*": return fit(t, a * b)
    if op == "/": return fit(t, trunc_div(a, b))
    return fit(t, a - b * trunc_div(a, b))


def lit(v):
    return "Undefined" if v is None else str(v)


def edges(t):
    if t in SIGNED:
        m = most(t)
        return [None, -m, -m + 1, -2, -1, 0, 1, 2, 7, m - 1, m]
    top = 2 ** UNSIGNED[t] - 1
    return [0, 1, 2, 7, top // 2, top // 2 + 1, top - 1, top]


def divisors(t):
    if t in SIGNED:
        return [-1, 2, -3, most(t), -most(t)]
    return [1, 2, 3, 2 ** UNSIGNED[t] - 1]


def expect(t, name, want, case):
    code = 1 + case % 200
    if want is None:
        return f"if (not ({name} is Undefined)) {{ ret {code}; }}"
    if t in SIGNED:
        return f"if ({name} is Undefined) {{ ret {code}; }} if ({name} != {lit(want)}) {{ ret {code}; }}"
    return f"if ({name} != {lit(want)}) {{ ret {code}; }}"


def float_lit(x):
    return "%.0f.0" % x if x == int(x) else repr(x)


def arithmetic_program():
    """Globals carry the operands, so nothing can be worked out in advance, and every load and store of each type is on the path."""
    out = ["global {"]
    for t in list(SIGNED) + list(UNSIGNED):
        out.append(f"    {t} a_{t}; {t} b_{t};")
    out.append("}")
    case = 0
    names = []
    for t in list(SIGNED) + list(UNSIGNED):
        body = []
        for op in "+-*":
            for a in edges(t):
                for b in edges(t):
                    case += 1
                    body.append(f"{{ a_{t} = {lit(a)}; b_{t} = {lit(b)}; {t} r = a_{t} {op} b_{t}; {expect(t, 'r', model(t, op, a, b), case)} }}")
                    # Used straight away, with no store to cut it down to size, it still has to be right.
                    case += 1
                    if t in UNSIGNED:
                        body.append(f"{{ if ((a_{t} {op} b_{t}) != {lit(model(t, op, a, b))}) {{ ret {1 + case % 200}; }} }}")
                    elif model(t, op, a, b) is None:
                        body.append(f"{{ if (not ((a_{t} {op} b_{t}) is Undefined)) {{ ret {1 + case % 200}; }} }}")
        for op in "/%":
            for a in edges(t):
                for b in divisors(t):
                    case += 1
                    body.append(f"{{ a_{t} = {lit(a)}; {t} r = a_{t} {op} {b}; {expect(t, 'r', model(t, op, a, b), case)} }}")
        if t in SIGNED:
            for a in edges(t):
                case += 1
                want = None if a is None else -a
                body.append(f"{{ a_{t} = {lit(a)}; {t} r = -a_{t}; {expect(t, 'r', want, case)} }}")
        names.append(f"check_{t}")
        out.append(f"i64 check_{t}() {{\n" + "\n".join(body) + "\nret 0;\n}")
    calls = "\n".join(f"{{ i64 r = {n}() else {{ ret 250; }}; if (r != 0) {{ ret r; }} }}" for n in names)
    out.append(f"i64 main() {{\n{calls}\nret {PASSED};\n}}")
    return "\n".join(out), case


def compare_program():
    out = ["global {"]
    types = list(SIGNED) + list(UNSIGNED)
    for t in types:
        out.append(f"    {t} a_{t}; {t} b_{t};")
    out.append("}")
    body = []
    case = 0
    ops = {"<": lambda a, b: a < b, "<=": lambda a, b: a <= b, ">": lambda a, b: a > b, ">=": lambda a, b: a >= b,
           "==": lambda a, b: a == b, "!=": lambda a, b: a != b}
    for t in types:
        vals = [v for v in edges(t) if v is not None]
        for a in vals:
            for b in vals:
                for op, f in ops.items():
                    case += 1
                    code = 1 + case % 200
                    pa = f"{t} x = a_{t}; if (x is Undefined) {{ ret 251; }} {t} y = b_{t}; if (y is Undefined) {{ ret 251; }}" if t in SIGNED else f"{t} x = a_{t}; {t} y = b_{t};"
                    check = f"if (not r) {{ ret {code}; }}" if f(a, b) else f"if (r) {{ ret {code}; }}"
                    body.append(f"{{ a_{t} = {a}; b_{t} = {b}; {pa} bool r = x {op} y; {check} }}")
    out.append("i64 main() {\n" + "\n".join(body) + f"\nret {PASSED};\n}}")
    return "\n".join(out), case


def cast_model(frm, to, v):
    if to in UNSIGNED:
        return wrap(to, v)
    return fit(to, v)


def cast_program():
    types = list(SIGNED) + list(UNSIGNED)
    out = ["global {"]
    for t in types:
        out.append(f"    {t} a_{t};")
    out.append("}")
    body = []
    case = 0
    for frm in types:
        for to in types:
            for v in edges(frm):
                if v is None and to in UNSIGNED:
                    continue
                case += 1
                proof = f"if (x is Undefined) {{ ret 252; }}" if frm in SIGNED and to in UNSIGNED else ""
                body.append(f"{{ a_{frm} = {lit(v)}; {frm} x = a_{frm}; {proof} {to} r = x as {to}; {expect(to, 'r', cast_model(frm, to, v), case)} }}")
    out.append("i64 main() {\n" + "\n".join(body) + f"\nret {PASSED};\n}}")
    return "\n".join(out), case


def float_program():
    body = []
    case = 0
    ints = [0, 1, -1, 7, -7, 2 ** 31, -(2 ** 31), 2 ** 53 + 1, 2 ** 62 + 513, -(2 ** 62) - 513, 2 ** 63 - 1, -(2 ** 63) + 1]
    for v in ints:
        case += 1
        code = 1 + case % 200
        want = float(v)
        body.append(f"{{ gi = {v}; i64 x = gi; if (x is Undefined) {{ ret 252; }} f64 r = x as f64; if (r != {float_lit(want)}) {{ ret {code}; }} }}")
    for v in [0, 1, 2 ** 53 + 1, 2 ** 63, 2 ** 63 + 1025, 2 ** 63 + 1024, 2 ** 64 - 1, 2 ** 64 - 1025]:
        case += 1
        code = 1 + case % 200
        body.append(f"{{ gu = {v}; f64 r = gu as f64; if (r != {float_lit(float(v))}) {{ ret {code}; }} }}")
    for v, want in [(0.0, 0), (1.5, 1), (-1.5, -1), (1000000.0, 1000000), (9007199254740992.0, 2 ** 53), (9223372036854775808.0, None),
                    (-9223372036854775808.0, None), (100000000000000000000.0, None)]:
        case += 1
        code = 1 + case % 200
        body.append(f"{{ gf = {float_lit(v)}; i64 r = gf as i64; {expect('i64', 'r', want, case)} }}")
    for v, t, want in [(300.0, "i8", None), (100.0, "i8", 100), (40000.0, "i16", None), (3000000000.0, "i32", None), (300.0, "u8", 44), (70000.0, "u16", 4464)]:
        case += 1
        body.append(f"{{ gf = {float_lit(v)}; {t} r = gf as {t}; {expect(t, 'r', want, case)} }}")
    # NaN does not fit a signed type, compares false with everything, and != is true.
    body.append("{ gf = 0.0; f64 n = gf / gf; i64 r = n as i64; if (not (r is Undefined)) { ret 201; } if (n == n) { ret 202; } if (n < 1.0) { ret 203; } if (n <= 1.0) { ret 204; } if (n > 1.0) { ret 205; } if (n >= 1.0) { ret 206; } if (not (n != n)) { ret 207; } }")
    a, b = 1.5, 0.1
    for op, want in [("+", a + b), ("-", a - b), ("*", a * b), ("/", a / b)]:
        case += 1
        code = 1 + case % 200
        body.append(f"{{ gf = 1.5; gg = 0.1; f64 r = gf {op} gg; f64 w = gf {op} gg; if (r != w) {{ ret {code}; }} }}")
    body.append("{ gf = 2.5; f64 r = -gf; if (r != -2.5) { ret 208; } if (r + 2.5 != 0.0) { ret 209; } }")
    src = "global { i64 gi; u64 gu; f64 gf; f64 gg; }\ni64 main() {\n" + "\n".join(body) + f"\nret {PASSED};\n}}"
    return src, case


PRINT = "host void print(read u8[] text) = 1;\n"

# Each program, what it should exit with, and what it should print.
PROGRAMS = [
    ("the smallest", "i64 main() { ret 5; }", 5, ""),
    ("a string", PRINT + 'i64 main() { print("hello\\n"); ret 0; }', 0, "hello\n"),
    ("the same string twice", PRINT + 'i64 main() { print("ab"); print("ab"); print("b"); ret 0; }', 0, "ababb"),
    ("a string with every length mod 4", PRINT + 'i64 main() { print("a"); print("bc"); print("def"); print("ghij"); print("klmno"); ret 0; }', 0, "abcdefghijklmno"),
    ("a global's initial values", "global { i64 a = 3; u8 b = 200; i8 c = -5; bool d = true; u64 e = 88172645463325252; f64 f = 1.5; i32 g; }\n"
     "i64 main() { i64 a2 = a; if (a2 is Undefined) { ret 1; } if (a2 != 3) { ret 1; } if (b != 200) { ret 2; } i8 c2 = c; if (c2 is Undefined) { ret 3; } if (c2 != -5) { ret 3; } if (not d) { ret 4; }"
     " if (e != 88172645463325252) { ret 5; } if (f != 1.5) { ret 6; } i32 g2 = g; if (g2 is Undefined) { ret 7; } if (g2 != 0) { ret 7; } ret 42; }", 42, ""),
    ("recursion", "i64 fact(i64 n) { if (n is Undefined) { ret n; } if (n <= 1) { ret 1; } i64 r = fact(n - 1) else { ret Undefined; }; ret n * r; }\n"
     "i64 main() { i64 r = fact(5) else { ret 1; }; ret r; }", 120, ""),
    ("recursion and temporaries", "i64 f(i64 n) { if (n is Undefined) { ret n; } if (n <= 0) { ret 0; } i64 m = n - 1 else { ret 0; }; ret n + f(m) * 2 - f(m); }\n"
     "i64 main() { i64 r = f(6) else { ret 1; }; ret r; }", 21, ""),
    ("arguments past the registers", "i64 f(i64 a, i64 b, i64 c, i64 d, i64 e, i64 f2, i64 g, i64 h) { ret a + b * 2 + c * 3 + d * 4 + e * 5 + f2 * 6 + g * 7 + h * 8; }\n"
     "i64 main() { i64 r = f(1, 2, 3, 4, 5, 6, 7, 8) else { ret 1; }; ret r; }", 204, ""),
    ("narrow arguments past the registers", "i64 f(i64 a, i64 b, i64 c, i64 d, i64 e, i8 g, u8 h) { if (g is Undefined) { ret 100; } ret g as i64 + h as i64; }\n"
     "i64 main() { i64 r = f(1, 2, 3, 4, 5, Undefined, 7) else { ret 1; }; ret r; }", 100, ""),
    ("edit on a scalar", "void bump(edit i64 x) { x = x + 1; }\ni64 main() { i64 a = 4; bump(a); bump(a); if (a is Undefined) { ret 1; } ret a; }", 6, ""),
    ("read and edit on a narrow scalar", "i64 get(read i8 x) { if (x is Undefined) { ret 9; } ret x as i64; }\nvoid set(edit i8 x) { x = Undefined; }\n"
     "i64 main() { i8 a = 4; i64 b = get(a) else { ret 1; }; set(a); i64 c = get(a) else { ret 2; }; ret b * 10 + c; }", 49, ""),
    ("a struct by value is a copy", "struct P { i64 x; u8 y; i32 z; }\nvoid f(P p) { p.x = 9; p.y = 9; }\n"
     "i64 main() { P p = 0; p.x = 1; p.y = 2; p.z = 3; f(p); i64 x = p.x; i32 z = p.z; if (x is Undefined) { ret 1; } if (z is Undefined) { ret 1; } ret x * 100 + p.y as i64 * 10 + z as i64; }", 123, ""),
    ("a struct by value can be read", "struct P { i64 x; u8 y; }\ni64 f(P p) { i64 x = p.x; if (x is Undefined) { ret 1; } ret x * 10 + p.y as i64; }\n"
     "i64 main() { P p = 0; p.x = 5; p.y = 6; i64 r = f(p) else { ret 2; }; ret r; }", 56, ""),
    ("an array by value can be read", "i64 f(u8[3] a) { ret a[2] as i64; }\ni64 main() { u8[3] a = 0; a[2] = 9; i64 r = f(a) else { ret 2; }; ret r; }", 9, ""),
    ("a struct's layout, as a host sees it", "struct Q { u8 a; i64 b; u16 c; }\nhost void dump(read Q q) = 1;\n"
     "i64 main() { Q q = 0; q.a = 65; q.b = 66; q.c = 67; dump(q); ret 0; }", 0, "A" + "\0" * 7 + "B" + "\0" * 7 + "C" + "\0" * 7),
    ("a struct by edit", "struct P { i64 x; u8 y; }\nvoid f(edit P p) { p.x = 9; p.y = 8; }\ni64 main() { P p = 0; f(p); i64 x = p.x; if (x is Undefined) { ret 1; } ret x * 10 + p.y as i64; }", 98, ""),
    ("a struct returned", "struct P { i64 x; i64 y; }\nP mk(i64 a, i64 b) { P p = 0; p.x = a; p.y = b; ret p; }\n"
     "i64 main() { P p = mk(3, 4); P q = mk(5, 6); i64 r = p.x * 10 + p.y + q.x * 1000 + q.y * 100 else { ret 1; }; ret r; }", 5634 % 256, ""),
    ("a struct returned among temporaries", "struct P { i64 x; }\nP mk(i64 a) { P p = 0; p.x = a; ret p; }\ni64 g(P p) { ret p.x; }\n"
     "i64 main() { i64 r = g(mk(1)) * 100 + g(mk(2)) * 10 + g(mk(3)) else { ret 1; }; ret r; }", 123, ""),
    ("a struct assigned", "struct P { i64 x; u16 y; }\nglobal { P g; }\ni64 main() { P a = 0; a.x = 7; a.y = 8; g = a; a.x = 0; P b = g; i64 x = b.x; if (x is Undefined) { ret 1; } ret x * 10 + b.y as i64; }", 78, ""),
    ("struct layout", "struct Q { u8 a; i64 b; u16 c; }\nstruct R { u8 a; Q q; u8 z; }\nglobal { R[2] rs; }\n"
     "i64 main() { rs[1].q.b = 5; rs[1].q.c = 6; rs[1].a = 7; rs[1].z = 8; rs[0].z = 9; i64 b = rs[1].q.b; if (b is Undefined) { ret 1; } ret b * 1000 + rs[1].q.c as i64 * 100 + rs[1].a as i64 * 10 + rs[1].z as i64 + rs[0].z as i64; }", 5687 % 256, ""),
    ("an array cleared", "i64 main() { u8[32] a = 0; a[31] = 1; a = 0; ret a[31] as i64 + 3; }", 3, ""),
    ("arrays by read, and their length", "i64 sum(read u8[] a) { i64 s = 0; for (i64 i = 0; i < a.len; i++) { s = s + a[i] as i64; } ret s; }\n"
     "i64 main() { u8[3] a = 0; a[0] = 1; a[1] = 2; a[2] = 3; i64 r = sum(a) else { ret 1; }; ret r; }", 6, ""),
    ("an unsized array past the registers",
     "i64 f(i64 a, i64 b, i64 c, i64 d, read u8[] x) { i64 k = 1; if (k in 0..x.len) { ret x.len * 10 + x[k] as i64; } ret 0; }\n"
     "i64 main() { u8[3] a = 0; a[1] = 4; i64 r = f(0, 0, 0, 0, a) else { ret 1; }; ret r; }", 34, ""),
    ("an array of wide elements", "global { i32[5] a; }\ni64 main() { for (i64 i = 0; i < 5; i++) { a[i] = (i * 3) as i32; } i32 v = a[4]; if (v is Undefined) { ret 1; } ret v as i64; }", 12, ""),
    ("two dimensions", "global { u8[3][5] a; }\ni64 main() { a[2][4] = 7; a[1][4] = 2; a[2][3] = 1; ret a[2][4] as i64 * 10 + a[1][4] as i64 + a[2][3] as i64; }", 73, ""),
    ("the right side of and only runs if needed", PRINT + 'bool t(read u8[] s) { print(s); ret true; }\nbool u(read u8[] s) { print(s); ret false; }\n'
     'i64 main() { if (u("a") and t("b")) { ret 1; } if (t("c") and u("d")) { ret 1; } if (t("e") or u("f")) { } else { ret 1; } if (u("g") or t("h")) { } else { ret 1; } ret 0; }', 0, "acdegh"),
    ("not", "i64 main() { bool a = true; bool b = not a; if (b) { ret 1; } if (!b) { ret 2; } ret 3; }", 2, ""),
    ("break and continue", "i64 main() { i64 s = 0; for (i64 i = 0; i < 10; i++) { if (i == 2) { continue; } if (i == 5) { break; } s = s * 10 + i; } ret s; }", 134, ""),
    ("nested loops, and a while", "i64 main() { i64 s = 0; i64 k = 0; while (true) { if (k is Undefined) { ret 1; } if (k >= 3) { break; } for (i64 i = 0; i < 4; i++) { if (i == 2) { break; } s = s + 1; } k = k + 1; } ret s; }", 6, ""),
    ("counting down", "i64 main() { i64 s = 0; for (i64 i = 3; i >= 1; i--) { s = s * 10 + i; } ret s; }", 321 % 256, ""),
    ("++ and -- at every width", "global { i8 a = 126; u8 b = 255; u16 c; i64 d; }\ni64 main() { a++; b++; c--; d--; a++; i8 x = a; if (not (x is Undefined)) { ret 1; } if (b != 0) { ret 2; } if (c != 65535) { ret 3; } i64 e = d; if (e is Undefined) { ret 4; } if (e != -1) { ret 4; } ret 9; }", 9, ""),
    ("in", "i64 t(i64 v) { if (v is Undefined) { ret 0; } if (v in 2..5) { ret 1; } ret 0; }\ni64 main() { i64 a = t(1) + t(2) * 2 + t(4) * 4 + t(5) * 8 else { ret 99; }; ret a; }", 6, ""),
    ("in on unsigned", "global { u8 g = 200; }\ni64 main() { u8 v = g; if (v in 1..201) { ret 1; } ret 0; }", 1, ""),
    ("else takes Undefined", "i64 main() { i64 a = Undefined; i64 b = a else { ret 8; }; ret b; }", 8, ""),
    ("assign with else", "global { i64 g; }\ni64 main() { i64 a = 0; g = Undefined; a = g else { ret 8; }; ret a; }", 8, ""),
    ("skip", "i64 f() { i64 a = Undefined; i64 b = a skip; ret 1; }\ni64 main() { i64 r = f(); if (r is Undefined) { ret 8; } ret 9; }", 8, ""),
    ("skip leaves nothing behind", "i64 f(i64 x) { i64 b = x skip; ret b + 1; }\ni64 main() { i64 r = f(1) else { ret 1; }; i64 s = f(Undefined); if (s is Undefined) { ret r + 4; } ret 2; }", 6, ""),
    ("pointers", "struct P { i64 x; }\nglobal { i64 g; P s; u8[4] a; }\nvoid f(i64 *p) { if (p is Undefined) { ret; } *p = 3; }\n"
     "i64 main() { i64 *p = &g; f(p); i64 ptr q = adr g; i64 v = ptr q; P *r = &s; r.x = 4; P *r2 = &s; (*r2).x = (*r2).x + 1; u8 *b = &a[2]; *b = 6; i64 w = s.x; if (v is Undefined) { ret 1; } if (w is Undefined) { ret 1; } ret v * 100 + w * 10 + a[2] as i64; }", 356 % 256, ""),
    ("a pointer that is Undefined", "i64 main() { i64 *p = Undefined; if (p is Undefined) { ret 4; } ret 5; }", 4, ""),
    ("a local's slot used again", "i64 main() { i64 s = 0; { i64 a = 5; s = a; } { i64 b = 2; s = s * 10 + b; } ret s; }", 52, ""),
    ("names with a dash", "i64 a-b(i64 c-d) { ret c-d + 1; }\ni64 main() { i64 r = a-b(2) else { ret 9; }; ret r; }", 3, ""),
    ("unsigned as 64 bits, with large constants", "global { u64 s = 88172645463325252; }\ni64 main() { s = s * 6364136223846793005 + 1442695040888963407; u64 t = s / 72057594037927936; i64 r = t as i64 else { ret 1; }; ret r; }", 189, ""),
    ("a literal adopts a float", "global { f64 f = 1.5; }\ni64 main() { f64 g = f + 1; if (g != 2.5) { ret 1; } if (2 < g) { ret 7; } ret 3; }", 7, ""),
    ("a function ending with no ret", "global { i64 g; }\nvoid f() { g = 6; }\ni64 main() { f(); i64 v = g; if (v is Undefined) { ret 1; } ret v; }", 6, ""),
    ("casts of literals", "i64 main() { u8 a = 300 as u8; i8 b = 300 as i8; u8 c = -1 as u8; if (a != 44) { ret 1; } if (not (b is Undefined)) { ret 2; } if (c != 255) { ret 3; } ret 4; }", 4, ""),
    ("labels", "@N (4)\n@TWICE (N * 2)\nglobal { u8[TWICE] a; }\ni64 main() { a[TWICE - 1] = N; ret a[7] as i64 + TWICE; }", 12, ""),
]


def deep(n):
    """So many nested operations that the temporaries run out, with calls among them, which have to keep what the others hold."""
    expr = "one()"
    for i in range(n):
        expr = f"(one() + {expr} * 2 - g)" if i % 3 else f"(g + (one() + {expr}))"
    return "global { i64 g = 1; }\ni64 one() { ret 1; }\n" + f"i64 main() {{ i64 r = {expr} else {{ ret 1; }}; ret r; }}"


def deep_value(n):
    v = 1
    for i in range(n):
        v = (1 + v * 2 - 1) if i % 3 else (1 + (1 + v))
    return v


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, **kw)


def compile_and_run(mfc, src, tmp, allow=("--allow", "1"), stack=None):
    fahr = os.path.join(tmp, "t.fahr")
    asm = os.path.join(tmp, "t.nfahr")
    nfb = os.path.join(tmp, "t.nfb")
    with open(fahr, "w", encoding="utf8") as f:
        f.write(src)
    args = [mfc, fahr, "-o", asm] + (["--stack", str(stack)] if stack else [])
    done = run(args, text=True, errors="replace")
    if done.returncode != 0:
        return None, f"mfc exited {done.returncode}: {done.stderr.strip()[-300:]}", b""
    done = run([os.path.join(NF, "nfas"), asm, "-o", nfb], text=True, errors="replace")
    if done.returncode != 0:
        return None, f"nfas exited {done.returncode}: {done.stderr.strip()[-300:]}", b""
    done = run([os.path.join(NF, "nfrun"), *allow, nfb])
    return done.returncode, done.stderr.decode("utf8", "replace"), done.stdout


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    if not os.path.exists(os.path.join(NF, "nfas")) or not os.path.exists(os.path.join(NF, "nfrun")):
        print(f"FAIL gen: no nfas and nfrun in {NF}: build nanoFahr, or set NANOFAHR")
        return 1
    bad = []
    counts = {}
    with tempfile.TemporaryDirectory() as tmp:
        for mfc in sys.argv[1:]:
            code, err, out = compile_and_run(mfc, open(os.path.join(ROOT, "examples", "life.fahr"), encoding="utf8").read(), tmp)
            hand = os.path.join(tmp, "hand.nfb")
            run([os.path.join(NF, "nfas"), os.path.join(ROOT, "examples", "life.nfahr"), "-o", hand], check=True)
            want = run([os.path.join(NF, "nfrun"), "--allow", "1", hand])
            if code != want.returncode or out != want.stdout or code != 5:
                bad.append(f"life: exit {code} {err[:200]}, and by hand {want.returncode}, or its output differs")
            for name, src, exit_code, stdout in PROGRAMS:
                code, err, out = compile_and_run(mfc, src, tmp)
                if code is None:
                    bad.append(f"{name}: {err}")
                elif exit_code is not None and (code != exit_code or out.decode("utf8", "replace") != stdout):
                    bad.append(f"{name}: exit {code}, wanted {exit_code}: {out[:80]!r} {err[:200]}")
            for src_fn in (arithmetic_program, compare_program, cast_program, float_program):
                src, cases = src_fn()
                counts[src_fn.__name__] = cases
                code, err, out = compile_and_run(mfc, src, tmp, stack=1 << 20)
                if code != PASSED:
                    bad.append(f"{src_fn.__name__}: exit {code}, wanted {PASSED}, so a case differs from the model: {err[:300]}")
            for n in (3, 6, 12, 40):
                code, err, out = compile_and_run(mfc, deep(n), tmp)
                if code != deep_value(n) % 256 and deep_value(n) < 2 ** 62:
                    bad.append(f"depth {n}: exit {code}, wanted {deep_value(n) % 256}: {err[:200]}")
            # Stack overflow stops the program at the machine, and the globals above the stack are out of its way.
            for name, src in [("a recursion that never ends", "i64 f(i64 n) { ret f(n) + 1; }\ni64 main() { i64 r = f(1) else { ret 1; }; ret r; }"),
                              ("a frame larger than the stack", "void f() { u8[100000] a = 0; a[0] = 1; }\ni64 main() { f(); ret 0; }"),
                              # The local's own address wraps back into memory, so only the check at the function's start can stop this.
                              ("a frame larger than the stack, touched only at its top", "i64 f() { u8[100000] a; i64 x = 3; ret x; }\ni64 main() { i64 r = f() else { ret 1; }; ret r; }")]:
                code, err, out = compile_and_run(mfc, src, tmp, stack=4096)
                if code is None or "memory" not in err.lower():
                    bad.append(f"{name}: exit {code}, and no memory fault: {err[:200]}")
            # Every example in the reference has to reach the assembler, apart from what is not built yet.
            examples = 0
            for page in sorted(glob.glob(os.path.join(ROOT, "docs", "reference", "*.md"))):
                with open(page, encoding="utf8") as f:
                    text = f.read()
                for code_text in re.findall(r"```fahr\n(.*?)```", text, re.S):
                    if re.search(r"\b(alloc|free)\b", code_text):
                        continue
                    examples += 1
                    code, err, out = compile_and_run(mfc, code_text, tmp)
                    if code is None:
                        bad.append(f"{os.path.basename(page)}: {err}")
            counts["examples"] = examples
            fahr = os.path.join(ROOT, "examples", "fire.fahr")
            asm = os.path.join(tmp, "fire.nfahr")
            done = run([mfc, fahr, "-o", asm], text=True)
            if done.returncode != 0 or run([os.path.join(NF, "nfas"), asm, "-o", asm + ".nfb"]).returncode != 0:
                bad.append("the fire does not compile")
    if bad:
        print("FAIL gen:\n  " + "\n  ".join(bad[:30]))
        return 1
    print(f"PASS gen: life, {len(PROGRAMS)} programs, {sum(v for k, v in counts.items() if k != 'examples')} model cases, {counts['examples']} examples, on {len(sys.argv) - 1} builds")
    return 0


if __name__ == "__main__":
    sys.exit(main())
